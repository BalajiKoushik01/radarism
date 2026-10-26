#pragma once
// Connect dialog for live sources (header-only, no moc needed).
#include <QComboBox>
#include <QDialog>
#include <QApplication>
#include <QDialogButtonBox>
#include <QFileInfo>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSettings>
#include <QTimer>
#include <QSpinBox>
#include <QVBoxLayout>
#include "sigan/live/scpi.hpp"
#include "sigan/live/source_spec.hpp"
#include "sigan/live/transport.hpp"
#include "sigan/units.hpp"

class LiveDialog : public QDialog {
public:
    explicit LiveDialog(QWidget* parent = nullptr) : QDialog(parent) {
        setWindowTitle("Connect live source");
        auto* lay = new QVBoxLayout(this);
        auto* form = new QFormLayout;
        lay->addLayout(form);
        kind_ = new QComboBox;
        kind_->addItems({"Built-in simulator", "Oscilloscope / digitizer (LAN, SCPI)", "Oscilloscope / digitizer (USB-TMC)",
                         "I/Q stream: TCP connect (SDR bridge)", "I/Q stream: TCP listen", "I/Q stream: file or pipe (- = stdin)"});
        form->addRow("Source", kind_);
        sim_ = new QComboBox; sim_->addItems({"LFM, two moving targets", "Barker-13, one target"});
        form->addRow("Scenario", sim_);
        host_ = new QLineEdit("192.168.0.10"); form->addRow("Host / path", host_);
        port_ = new QSpinBox; port_->setRange(1, 65535); port_->setValue(5025); form->addRow("Port", port_);
        profile_ = new QComboBox; profile_->addItems({"Keysight / Agilent / Infiniium", "Rohde & Schwarz (RTx / MXO / FSW-IQ)"});
        form->addRow("Instrument family", profile_);
        chI_ = new QSpinBox; chI_->setRange(1, 8); chI_->setValue(1); form->addRow("I channel", chI_);
        chQ_ = new QSpinBox; chQ_->setRange(0, 8); chQ_->setValue(2); chQ_->setToolTip("0 = single real (IF/RF) channel");
        form->addRow("Q channel (0 = real IF)", chQ_);
        ifHz_ = new QLineEdit("0"); form->addRow("IF frequency (real channel)", ifHz_);
        points_ = new QLineEdit("0"); points_->setToolTip("0 = keep the instrument's record length"); form->addRow("Record length (points)", points_);
        fmt_ = new QComboBox; fmt_->addItems({"cf32", "ci16", "ci8", "cu8"}); form->addRow("Stream format", fmt_);
        fs_ = new QLineEdit("10M"); form->addRow("Sample rate (streams)", fs_);
        fc_ = new QLineEdit("10G"); form->addRow("Radar carrier fc", fc_);
        hint_ = new QLabel;
        hint_->setWordWrap(true);
        hint_->setStyleSheet("color:#9aa4b2");
        lay->addWidget(hint_);
        result_ = new QLabel;
        result_->setWordWrap(true);
        result_->setTextFormat(Qt::RichText);
        lay->addWidget(result_);
        auto* tb = new QPushButton("Test connection");
        tb->setToolTip("Checks the address and asks the instrument to identify itself (*IDN?). Nothing is changed on the instrument.");
        lay->addWidget(tb);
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
        connect(kind_, &QComboBox::currentIndexChanged, this, [this] { refresh(); });
        QSettings s;
        kind_->setCurrentIndex(s.value("live/kind", 1).toInt());
        host_->setText(s.value("live/host", "192.168.0.10").toString());
        port_->setValue(s.value("live/port", 5025).toInt());
        profile_->setCurrentIndex(s.value("live/profile", 0).toInt());
        chI_->setValue(s.value("live/chI", 1).toInt());
        chQ_->setValue(s.value("live/chQ", 2).toInt());
        ifHz_->setText(s.value("live/if", "0").toString());
        points_->setText(s.value("live/points", "0").toString());
        fs_->setText(s.value("live/fs", "10M").toString());
        fc_->setText(s.value("live/fc", "10G").toString());
        refresh();
        if (qEnvironmentVariableIsSet("SIGAN_DIALOG_TEST")) QTimer::singleShot(400, this, [this] { runTest(); });   // testing aid
    }

    sigan::live::SourceSpec spec() const { return spec_; }
    double fc() const { return fcv_; }

private:
    void refresh() {
        const int k = kind_->currentIndex();
        const bool sim = k == 0, lan = k == 1, usb = k == 2, tc = k == 3, tl = k == 4, fl = k == 5;
        auto show = [this](QWidget* w, bool v) {
            w->setVisible(v);
            if (auto* l = qobject_cast<QFormLayout*>(layout()->itemAt(0)->layout())) if (auto* lb = l->labelForField(w)) lb->setVisible(v);
        };
        show(sim_, sim);
        show(host_, lan || usb || tc || fl);
        show(port_, lan || tc || tl);
        show(profile_, lan || usb);
        show(chI_, lan || usb);
        show(chQ_, lan || usb);
        show(ifHz_, lan || usb);
        show(points_, lan || usb);
        show(fmt_, tc || tl || fl);
        show(fs_, tc || tl || fl);
        show(fc_, !sim);
        if (lan && port_->value() == 5555) port_->setValue(5025);
        if (tc && port_->value() == 5025) port_->setValue(5555);
        hint_->setText(sim ? "Generates bursts continuously. Use it to try the live display without hardware."
            : (lan || usb) ? "A signal generator only outputs signals. To analyse live, connect its output (or the radar's) to an oscilloscope or digitizer "
                             "and enter that instrument here. Triggered acquisitions give absolute range."
                           : "Free-running I/Q has no trigger, so ranges are relative to the strongest return. The sample rate must be given.");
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
    // returns true when the hardware answered (or nothing needs to be reachable for this source)
    bool runTest() {
        using namespace sigan::live;
        const int k = kind_->currentIndex();
        const QString h = host_->text().trimmed();
        QApplication::setOverrideCursor(Qt::WaitCursor);
        struct Restore { ~Restore() { QApplication::restoreOverrideCursor(); } } restore;
        std::string err;
        if (k == 0) { say("The simulator needs no hardware.", true); return true; }
        if (k == 1 || k == 3) {
            if (!plausibleHost(h)) { say("That is not a valid IP address or host name (example: 192.168.0.10).", false); return false; }
            auto t = tcp_connect(h.toStdString(), port_->value(), 3000, err);
            if (!t) { say(QString("No answer from %1:%2. Check the cable / network, the address, and that the instrument's LAN/SCPI server is enabled. (%3)")
                              .arg(h).arg(port_->value()).arg(QString::fromStdString(err)), false); simBtn_->setVisible(true); return false; }
            if (k == 3) { say(QString("Connected to %1:%2.").arg(h).arg(port_->value()), true); return true; }
            ScpiClient c(std::move(t));
            std::string id;
            if (!c.query("*IDN?", id, 3000, err)) {
                say(QString("The port is open but the instrument did not answer *IDN? (%1). Check that this is the SCPI socket port (usually 5025).")
                        .arg(QString::fromStdString(err)), false);
                simBtn_->setVisible(true);
                return false;
            }
            while (!id.empty() && (id.back() == '\n' || id.back() == '\r')) id.pop_back();
            say("Connected: <b>" + QString::fromStdString(id).toHtmlEscaped() + "</b>", true);
            return true;
        }
        if (k == 2) {
            if (h.isEmpty() || !QFileInfo::exists(h)) { say("USB device not found. Plug it in and use its path, e.g. /dev/usbtmc0 (needs the usbtmc driver and read/write permission).", false); simBtn_->setVisible(true); return false; }
            auto t = open_path(h.toStdString(), true, err);
            if (!t) { say("Cannot open " + h.toHtmlEscaped() + ": " + QString::fromStdString(err).toHtmlEscaped(), false); simBtn_->setVisible(true); return false; }
            say("USB device opened.", true);
            return true;
        }
        if (k == 4) { say(QString("Will listen on port %1 and wait for the sender to connect.").arg(port_->value()), true); return true; }
        if (h != "-" && !QFileInfo::exists(h)) { say("File or pipe not found.", false); simBtn_->setVisible(true); return false; }
        say("Source found.", true);
        return true;
    }
    void useSim() {
        kind_->setCurrentIndex(0);
        if (validate()) accept();
    }
    void onConnect() {
        if (!validate()) return;
        if (kind_->currentIndex() != 0 && !runTest()) {
            const auto r = QMessageBox::question(this, "Hardware not connected",
                                                 "The hardware could not be reached.\n\nRun the built-in simulator instead?",
                                                 QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (r == QMessageBox::Yes) useSim();
            return;
        }
        accept();
    }
    bool validate() {
        using namespace sigan::live;
        const int k = kind_->currentIndex();
        SourceSpec s;
        double fs = 0, fc = 0, ifh = 0, pts = 0;
        if (!sigan::parse_value(fc_->text().toStdString(), fc) && k != 0) { hint_->setText("Carrier frequency is not a valid number."); return false; }
        if (k == 0) {
            s.kind = SourceSpec::Sim; s.sim.scenario = sim_->currentIndex(); s.sim.interval_ms = 150;
        } else if (k == 1 || k == 2) {
            s.kind = SourceSpec::Scope;
            s.scope.host = host_->text().trimmed().toStdString();
            if (k == 2) s.scope.usb_path = host_->text().trimmed().toStdString();
            s.scope.port = port_->value();
            s.scope.profile = profile_->currentIndex() == 0 ? ScopeProfile::Keysight : ScopeProfile::RohdeSchwarz;
            s.scope.ch_i = chI_->value(); s.scope.ch_q = chQ_->value();
            s.scope.fc = fc;
            sigan::parse_value(ifHz_->text().toStdString(), ifh); s.scope.if_hz = ifh;
            sigan::parse_value(points_->text().toStdString(), pts); s.scope.points = static_cast<long>(pts);
        } else {
            if (!sigan::parse_value(fs_->text().toStdString(), fs) || !(fs > 0)) { hint_->setText("Sample rate is required for a raw I/Q stream."); return false; }
            s.kind = SourceSpec::Stream;
            s.stream.kind = k == 3 ? StreamKind::TcpConnect : k == 4 ? StreamKind::TcpListen : StreamKind::Path;
            s.stream.host = host_->text().trimmed().toStdString();
            s.stream.path = host_->text().trimmed().toStdString();
            s.stream.port = port_->value();
            s.stream.format = fmt_->currentText().toStdString();
            s.stream.fs = fs; s.stream.fc = fc;
        }
        QSettings st;
        st.setValue("live/kind", k); st.setValue("live/host", host_->text()); st.setValue("live/port", port_->value());
        st.setValue("live/profile", profile_->currentIndex()); st.setValue("live/chI", chI_->value()); st.setValue("live/chQ", chQ_->value());
        st.setValue("live/if", ifHz_->text()); st.setValue("live/points", points_->text()); st.setValue("live/fs", fs_->text()); st.setValue("live/fc", fc_->text());
        spec_ = s; fcv_ = fc;
        return true;
    }
    QComboBox *kind_, *sim_, *profile_, *fmt_;
    QLineEdit *host_, *ifHz_, *points_, *fs_, *fc_;
    QSpinBox *port_, *chI_, *chQ_;
    QLabel *hint_, *result_;
    QPushButton* simBtn_;
    sigan::live::SourceSpec spec_;
    double fcv_ = 0.0;
};
