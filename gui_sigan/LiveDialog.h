#pragma once
// Connect dialog for live sources (header-only, no moc needed): pick the hardware from the drivers SigAn ships,
// scan the network, test the connection (the instrument is identified with *IDN?), fall back to the simulator.
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSpinBox>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <memory>
#include "sigan/live/devices.hpp"
#include "sigan/units.hpp"

class LiveDialog : public QDialog {
public:
    using DriverId = sigan::live::DriverId;
    explicit LiveDialog(QWidget* parent = nullptr) : QDialog(parent) {
        setWindowTitle("Connect hardware");
        auto* lay = new QVBoxLayout(this);
        form_ = new QFormLayout;
        lay->addLayout(form_);

        hw_ = new QComboBox;
        for (const auto& d : sigan::live::drivers()) hw_->addItem(QString("%1: %2").arg(d.category, d.label), static_cast<int>(d.id));
        form_->addRow("Hardware", hw_);
        conn_ = new QComboBox; conn_->addItems({"LAN (SCPI socket)", "USB (usbtmc device)"});
        form_->addRow("Connection", conn_);
        host_ = new QLineEdit("192.168.0.10"); form_->addRow("IP address / host / path", host_);
        port_ = new QSpinBox; port_->setRange(1, 65535); port_->setValue(5025); form_->addRow("Port", port_);
        found_ = new QComboBox; form_->addRow("Found on network", found_);
        chI_ = new QSpinBox; chI_->setRange(1, 8); chI_->setValue(1); form_->addRow("I channel", chI_);
        chQ_ = new QSpinBox; chQ_->setRange(0, 8); chQ_->setValue(2); chQ_->setToolTip("0 = single real (IF/RF) channel");
        form_->addRow("Q channel (0 = real IF)", chQ_);
        ifHz_ = new QLineEdit("0"); form_->addRow("IF frequency (real channel)", ifHz_);
        points_ = new QLineEdit("0"); points_->setToolTip("0 = keep the instrument's record length"); form_->addRow("Record length (points)", points_);
        fmt_ = new QComboBox; fmt_->addItems({"cf32", "ci16", "ci8", "cu8"}); form_->addRow("Stream format", fmt_);
        fs_ = new QLineEdit("10M"); form_->addRow("Sample rate", fs_);
        tune_ = new QLineEdit("0"); tune_->setToolTip("0 = same as the radar carrier. Use the IF frequency when a down-converter is in front of the dongle"); form_->addRow("Tuner frequency (SDR)", tune_);
        gain_ = new QLineEdit("auto"); form_->addRow("Gain dB (SDR)", gain_);
        sim_ = new QComboBox; sim_->addItems({"LFM, two moving targets", "Barker-13, one target"}); form_->addRow("Scenario", sim_);
        fc_ = new QLineEdit("10G"); form_->addRow("Radar carrier fc", fc_);

        hint_ = new QLabel; hint_->setWordWrap(true); hint_->setStyleSheet("color:#9aa4b2");
        lay->addWidget(hint_);
        result_ = new QLabel; result_->setWordWrap(true); result_->setTextFormat(Qt::RichText);
        lay->addWidget(result_);
        auto* row = new QHBoxLayout;
        scanBtn_ = new QPushButton("Scan network");
        scanBtn_->setToolTip("Looks for instruments with an open SCPI port on the local subnet and identifies them (*IDN?).");
        auto* tb = new QPushButton("Test connection");
        tb->setToolTip("Checks the address and identifies the instrument. Nothing is changed on the instrument.");
        row->addWidget(scanBtn_); row->addWidget(tb);
        lay->addLayout(row);
        connect(scanBtn_, &QPushButton::clicked, this, [this] { scan(); });
        connect(tb, &QPushButton::clicked, this, [this] { runTest(); });
        auto* bb = new QDialogButtonBox(QDialogButtonBox::Cancel);
        auto* ok = bb->addButton("Connect", QDialogButtonBox::AcceptRole);
        ok->setDefault(true);
        simBtn_ = bb->addButton("Use simulator instead", QDialogButtonBox::ActionRole);
        simBtn_->setVisible(false);
        connect(simBtn_, &QPushButton::clicked, this, [this] { useSim(); });
        lay->addWidget(bb);
        connect(bb, &QDialogButtonBox::accepted, this, [this] { onConnect(); });
        connect(bb, &QDialogButtonBox::rejected, this, &QDialog::reject);
        connect(hw_, &QComboBox::currentIndexChanged, this, [this] { driverChanged(); });
        connect(conn_, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
        connect(found_, &QComboBox::activated, this, [this](int i) { pickFound(i); });

        QSettings s;
        hw_->setCurrentIndex(std::clamp(s.value("live/hw", 0).toInt(), 0, hw_->count() - 1));
        conn_->setCurrentIndex(s.value("live/conn", 0).toInt());
        host_->setText(s.value("live/host", "192.168.0.10").toString());
        port_->setValue(s.value("live/port", currentDriver().default_port > 0 ? currentDriver().default_port : 5025).toInt());
        chI_->setValue(s.value("live/chI", 1).toInt());
        chQ_->setValue(s.value("live/chQ", 2).toInt());
        ifHz_->setText(s.value("live/if", "0").toString());
        points_->setText(s.value("live/points", "0").toString());
        fs_->setText(s.value("live/fs", "10M").toString());
        tune_->setText(s.value("live/tune", "0").toString());
        gain_->setText(s.value("live/gain", "auto").toString());
        fc_->setText(s.value("live/fc", "10G").toString());
        refresh();
        if (qEnvironmentVariableIsSet("SIGAN_DIALOG_TEST")) QTimer::singleShot(400, this, [this] { if (qEnvironmentVariable("SIGAN_DIALOG_TEST") == "scan") scan(); else runTest(); });   // testing aid
    }

    sigan::live::SourceSpec spec() const { return spec_; }
    double fc() const { return fcv_; }

private:
    const sigan::live::DriverInfo& currentDriver() const { return sigan::live::driver(static_cast<DriverId>(hw_->currentData().toInt())); }
    bool isScope() const { const auto id = currentDriver().id; return id == DriverId::KeysightScope || id == DriverId::RohdeScope || id == DriverId::TekScope || id == DriverId::RigolScope; }
    static sigan::live::ScopeProfile profileOf(DriverId id) {
        using sigan::live::ScopeProfile;
        return id == DriverId::RohdeScope ? ScopeProfile::RohdeSchwarz : id == DriverId::TekScope ? ScopeProfile::Tektronix : id == DriverId::RigolScope ? ScopeProfile::Rigol : ScopeProfile::Keysight;
    }
    void selectDriver(DriverId id) { const int i = hw_->findData(static_cast<int>(id)); if (i >= 0) hw_->setCurrentIndex(i); }
    void driverChanged() {
        const auto& d = currentDriver();
        if (d.default_port > 0) port_->setValue(d.default_port);
        simBtn_->setVisible(false);
        result_->clear();
        refresh();
    }
    void show(QWidget* w, bool v) {
        w->setVisible(v);
        if (auto* lb = form_->labelForField(w)) lb->setVisible(v);
    }
    void refresh() {
        const auto& d = currentDriver();
        const bool sc = isScope(), usb = sc && conn_->currentIndex() == 1;
        const bool rtl = d.id == DriverId::RtlSdr;
        const bool stream = d.id == DriverId::IqTcpConnect || d.id == DriverId::IqTcpListen || d.id == DriverId::IqFile;
        const bool sim = d.id == DriverId::Simulator;
        show(conn_, sc);
        show(host_, !sim && !(d.id == DriverId::IqTcpListen));
        show(port_, (sc && !usb) || rtl || d.id == DriverId::IqTcpConnect || d.id == DriverId::IqTcpListen);
        show(found_, sc && !usb && found_->count() > 0);
        show(chI_, sc); show(chQ_, sc); show(ifHz_, sc); show(points_, sc);
        show(fmt_, stream);
        show(fs_, stream || rtl);
        show(tune_, rtl); show(gain_, rtl);
        show(sim_, sim);
        show(fc_, !sim);
        scanBtn_->setVisible(sc && !usb);
        host_->setPlaceholderText(usb ? "/dev/usbtmc0" : d.id == DriverId::IqFile ? "capture.iq  (or - for stdin)" : "192.168.0.10");
        if (rtl && fs_->text() == "10M") fs_->setText("2.4M");
        hint_->setText(QString("<b>%1</b> (%2). %3").arg(d.label, d.status, d.notes) +
                       (sc ? "<br>A signal generator cannot be captured: put an oscilloscope or SDR on its output and select that here." : ""));
        adjustSize();
    }
    static bool plausibleHost(const QString& h) {
        static const QRegularExpression ip(R"(^(\d{1,3})\.(\d{1,3})\.(\d{1,3})\.(\d{1,3})$)");
        static const QRegularExpression name(R"(^[A-Za-z0-9]([A-Za-z0-9\-\.]*[A-Za-z0-9])?$)");
        const auto m = ip.match(h);
        if (m.hasMatch()) { for (int i = 1; i <= 4; ++i) if (m.captured(i).toInt() > 255) return false; return true; }
        return name.match(h).hasMatch();
    }
    void say(const QString& html, bool good) { result_->setText(QString("<span style='color:%1'>%2</span>").arg(good ? "#66bb6a" : "#ff8a80", html)); }

    // ---- network scan ----
    void scan() {
        scanBtn_->setEnabled(false);
        say("Scanning the local network (a few seconds) ...", true);
        auto out = std::make_shared<std::vector<sigan::live::FoundDevice>>();
        std::vector<std::string> hosts;
        const QString env = qEnvironmentVariable("SIGAN_SCAN_HOSTS");   // testing aid: comma-separated host list
        if (!env.isEmpty()) for (const auto& h : env.split(',', Qt::SkipEmptyParts)) hosts.push_back(h.trimmed().toStdString());
        QThread* t = QThread::create([out, hosts] {
            *out = hosts.empty() ? sigan::live::discover_lan() : sigan::live::discover_hosts(hosts, {5025, 5555, 4000, 1});
        });
        connect(t, &QThread::finished, this, [this, out, t] {
            t->deleteLater();
            scanBtn_->setEnabled(true);
            foundList_ = *out;
            found_->clear();
            for (const auto& f : foundList_)
                found_->addItem(QString("%1:%2  %3").arg(QString::fromStdString(f.host)).arg(f.port).arg(QString::fromStdString(f.cls.idn)));
            refresh();
            if (foundList_.empty()) { say("No SCPI instrument found on the local network. Check cable, subnet and that the instrument's LAN/SCPI server is on, or type its address.", false); return; }
            say(QString("Found %1 instrument(s). Pick one from the list.").arg(foundList_.size()), true);
            pickFound(0);
        });
        t->start();
    }
    void pickFound(int i) {
        if (i < 0 || i >= static_cast<int>(foundList_.size())) return;
        const auto& f = foundList_[static_cast<std::size_t>(i)];
        host_->setText(QString::fromStdString(f.host));
        if (f.cls.has_driver) selectDriver(f.cls.driver);
        port_->setValue(f.port);
        found_->setCurrentIndex(i);
        if (f.cls.has_driver) say(QString("Selected <b>%1</b> %2 (%3 driver).").arg(QString::fromStdString(f.cls.vendor), QString::fromStdString(f.cls.model), currentDriver().label), true);
        else say(QString::fromStdString(f.cls.advice).toHtmlEscaped(), false);
    }

    // ---- connection test ----
    // returns true when the selected hardware answered and can be captured from
    bool runTest() {
        using namespace sigan::live;
        const auto& d = currentDriver();
        const QString h = host_->text().trimmed();
        QApplication::setOverrideCursor(Qt::WaitCursor);
        struct Restore { ~Restore() { QApplication::restoreOverrideCursor(); } } restore;
        std::string err;
        switch (d.id) {
            case DriverId::Simulator: say("The simulator needs no hardware.", true); return true;
            case DriverId::IqTcpListen: say(QString("Will listen on port %1 and wait for the sender to connect.").arg(port_->value()), true); return true;
            case DriverId::IqFile:
                if (h != "-" && !QFileInfo::exists(h)) { say("File or pipe not found.", false); simBtn_->setVisible(true); return false; }
                say("Source found.", true); return true;
            default: break;
        }
        const bool usb = isScope() && conn_->currentIndex() == 1;
        if (usb) {
            if (h.isEmpty() || !QFileInfo::exists(h)) { say("USB device not found. Plug it in and enter its path, e.g. /dev/usbtmc0 (needs the usbtmc driver and read/write permission).", false); simBtn_->setVisible(true); return false; }
            auto t = open_path(h.toStdString(), true, err);
            if (!t) { say("Cannot open " + h.toHtmlEscaped() + ": " + QString::fromStdString(err).toHtmlEscaped(), false); simBtn_->setVisible(true); return false; }
            say("USB device opened.", true);
            return true;
        }
        if (!plausibleHost(h)) { say("That is not a valid IP address or host name (example: 192.168.0.10).", false); return false; }
        if (d.id == DriverId::RtlSdr || d.id == DriverId::IqTcpConnect) {
            auto t = tcp_connect(h.toStdString(), port_->value(), 3000, err);
            if (!t) { noAnswer(h, err); return false; }
            if (d.id == DriverId::RtlSdr) {
                unsigned char hdr[12]; std::size_t got = 0;
                const auto t0 = std::chrono::steady_clock::now();
                while (got < 12 && std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() < 3000) {
                    const long k = t->read(hdr + got, 12 - got, 300, err);
                    if (k < 0) break;
                    got += static_cast<std::size_t>(k);
                }
                if (got < 12 || std::string(reinterpret_cast<char*>(hdr), 4) != "RTL0") { say("The port is open but it is not an rtl_tcp server (no RTL0 header). Start it with: rtl_tcp -a 0.0.0.0", false); simBtn_->setVisible(true); return false; }
                say(QString("Connected to rtl_tcp at %1:%2.").arg(h).arg(port_->value()), true);
            } else say(QString("Connected to %1:%2.").arg(h).arg(port_->value()), true);
            return true;
        }
        // SCPI oscilloscope: connect, identify, check that the driver matches
        FoundDevice f;
        {
            auto t = tcp_connect(h.toStdString(), port_->value(), 3000, err);
            if (!t) { noAnswer(h, err); return false; }
        }
        if (!probe_scpi(h.toStdString(), port_->value(), 3000, 3000, f)) {
            say(QString("The port is open but the instrument did not answer *IDN?. Check that this is the SCPI socket port (5025 for Keysight / R&S, 4000 Tektronix, 5555 Rigol).").arg(h), false);
            simBtn_->setVisible(true);
            return false;
        }
        const auto& c = f.cls;
        const QString idn = QString::fromStdString(c.idn).toHtmlEscaped();
        if (!c.has_driver && (c.kind != DeviceClass::Unknown)) {
            say(QString("Connected: <b>%1</b><br>%2").arg(idn, QString::fromStdString(c.advice).toHtmlEscaped()), false);
            simBtn_->setVisible(true);
            return false;
        }
        if (c.has_driver && c.driver != d.id) {
            selectDriver(c.driver);
            say(QString("Connected: <b>%1</b><br>Detected a %2 instrument: switched to the %3 driver.").arg(idn, QString::fromStdString(c.vendor), currentDriver().label), true);
            return true;
        }
        say(c.kind == DeviceClass::Unknown ? QString("Connected: <b>%1</b><br>Not a model I recognise: using the selected driver.").arg(idn)
                                           : QString("Connected: <b>%1</b>").arg(idn), true);
        return true;
    }
    void noAnswer(const QString& h, const std::string& err) {
        say(QString("No answer from %1:%2. Check the cable / network, the address, and that the instrument's LAN / SCPI server is enabled. (%3)").arg(h).arg(port_->value()).arg(QString::fromStdString(err)), false);
        simBtn_->setVisible(true);
    }
    void useSim() {
        selectDriver(DriverId::Simulator);
        if (validate()) accept();
    }
    void onConnect() {
        if (!validate()) return;
        if (currentDriver().id != DriverId::Simulator) {
            const bool ok = runTest();
            if (!ok) {
                const auto r = QMessageBox::question(this, "Hardware not connected", "The hardware could not be used.\n\nRun the built-in simulator instead?", QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
                if (r == QMessageBox::Yes) useSim();
                return;
            }
            if (!validate()) return;   // the test may have switched the driver
        }
        accept();
    }
    bool validate() {
        using namespace sigan::live;
        const auto& d = currentDriver();
        SourceSpec s;
        double fs = 0, fc = 0, ifh = 0, pts = 0, tune = 0, gain = -1;
        const bool needFc = d.id != DriverId::Simulator;
        if (needFc && !sigan::parse_value(fc_->text().toStdString(), fc)) { say("Carrier frequency is not a valid number.", false); return false; }
        const QString h = host_->text().trimmed();
        if (d.id == DriverId::Simulator) {
            s.kind = SourceSpec::Sim; s.sim.scenario = sim_->currentIndex(); s.sim.interval_ms = 150;
        } else if (isScope()) {
            s.kind = SourceSpec::Scope;
            s.scope.host = h.toStdString();
            if (conn_->currentIndex() == 1) s.scope.usb_path = h.toStdString();
            s.scope.port = port_->value();
            s.scope.profile = profileOf(d.id);
            s.scope.ch_i = chI_->value(); s.scope.ch_q = chQ_->value();
            s.scope.fc = fc;
            sigan::parse_value(ifHz_->text().toStdString(), ifh); s.scope.if_hz = ifh;
            sigan::parse_value(points_->text().toStdString(), pts); s.scope.points = static_cast<long>(pts);
        } else if (d.id == DriverId::RtlSdr) {
            if (!sigan::parse_value(fs_->text().toStdString(), fs) || !(fs > 0)) { say("Sample rate is not a valid number.", false); return false; }
            RtlSpec r; r.host = h.toStdString(); r.port = port_->value(); r.fs = fs; r.fc = fc;
            if (sigan::parse_value(tune_->text().toStdString(), tune)) r.tune_hz = tune;
            if (sigan::parse_value(gain_->text().toStdString(), gain)) r.gain_db = gain;
            s.kind = SourceSpec::Stream; s.stream = rtl_stream_spec(r);
        } else {
            if (!sigan::parse_value(fs_->text().toStdString(), fs) || !(fs > 0)) { say("Sample rate is required for a raw I/Q stream.", false); return false; }
            s.kind = SourceSpec::Stream;
            s.stream.kind = d.id == DriverId::IqTcpConnect ? StreamKind::TcpConnect : d.id == DriverId::IqTcpListen ? StreamKind::TcpListen : StreamKind::Path;
            s.stream.host = h.toStdString(); s.stream.path = h.toStdString(); s.stream.port = port_->value();
            s.stream.format = fmt_->currentText().toStdString(); s.stream.fs = fs; s.stream.fc = fc;
        }
        QSettings st;
        st.setValue("live/hw", hw_->currentIndex()); st.setValue("live/conn", conn_->currentIndex()); st.setValue("live/host", host_->text());
        st.setValue("live/port", port_->value()); st.setValue("live/chI", chI_->value()); st.setValue("live/chQ", chQ_->value());
        st.setValue("live/if", ifHz_->text()); st.setValue("live/points", points_->text()); st.setValue("live/fs", fs_->text());
        st.setValue("live/tune", tune_->text()); st.setValue("live/gain", gain_->text()); st.setValue("live/fc", fc_->text());
        spec_ = s; fcv_ = fc;
        return true;
    }

    QFormLayout* form_;
    QComboBox *hw_, *conn_, *found_, *fmt_, *sim_;
    QLineEdit *host_, *ifHz_, *points_, *fs_, *tune_, *gain_, *fc_;
    QSpinBox *port_, *chI_, *chQ_;
    QLabel *hint_, *result_;
    QPushButton *simBtn_, *scanBtn_;
    std::vector<sigan::live::FoundDevice> foundList_;
    sigan::live::SourceSpec spec_;
    double fcv_ = 0.0;
};
