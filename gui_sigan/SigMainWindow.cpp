#include "SigMainWindow.h"

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QCloseEvent>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QInputDialog>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QMimeData>
#include <QOpenGLWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QSpinBox>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextStream>
#include <QTimer>
#include <QThread>
#include <QUrl>
#include <QVBoxLayout>
#include <cmath>
#include <fstream>

#include "LiveDialog.h"
#include "RdPlot.h"
#include "SeriesPlot.h"
#include "sigan/loaders.hpp"
#include "sigan/report_html.hpp"
#include "sigan/units.hpp"

using namespace sigan;

namespace {

struct ParamInfo { const char* label; const char* tip; };
const ParamInfo kInfo[] = {
    {"Sample rate [Hz]", "Complex sample rate of the capture"},
    {"Carrier [Hz]", "RF carrier. Only needed to turn Doppler into velocity"},
    {"PRI [s]", "Pulse repetition interval"},
    {"Pulse width [s]", "Transmitted pulse length"},
    {"Bandwidth [Hz]", "LFM sweep width or code chip bandwidth"},
    {"Range zero [samples]", "Sample index of the transmit instant (0 = capture starts at transmit)"},
    {"Code length", "Barker or Frank code length"},
};

const char* srcColor(Src s) {
    switch (s) {
        case Src::File: return "#6fe3a2";
        case Src::Estimated: return "#ffd166";
        case Src::Default: return "#ff9a8a";
        case Src::User: return "#8cc4ff";
        default: return "#8b97a6";
    }
}

template <class T>
void overlay(Field<T>& dst, const Field<T>& u) { if (u.known()) dst = u; }

Meta compose(Meta m, const Meta& u) {
    overlay(m.fs, u.fs); overlay(m.fc, u.fc); overlay(m.pri, u.pri); overlay(m.tau, u.tau);
    overlay(m.bandwidth, u.bandwidth); overlay(m.chirp_rate, u.chirp_rate); overlay(m.center_offset, u.center_offset);
    overlay(m.waveform, u.waveform); overlay(m.code_length, u.code_length); overlay(m.t0_samples, u.t0_samples);
    return m;
}

struct LoadOut { std::shared_ptr<Capture> cap; QString err; };
struct RunOut { std::shared_ptr<AnalysisData> data; QString err; };

LoadOut doLoad(QString path, QString fmt) {
    LoadOut o;
    try {
        o.cap = std::make_shared<Capture>(load_any(path.toStdString(), fmt.toStdString()));
    } catch (const std::exception& e) {
        o.err = QString::fromUtf8(e.what());
    }
    return o;
}

RunOut doRun(std::shared_ptr<Capture> cap, Meta base, Meta user, std::vector<std::string> notes, ProcOptions opt) {
    RunOut o;
    try {
        cap->notes = notes;
        cap->meta = compose(base, user);
        if (!cap->meta.fs.known() || !(cap->meta.fs.v > 0)) throw std::runtime_error("sample rate is unknown");
        Estimate e;
        if (!cap->rx.empty()) {
            estimate_structure(*cap, e);
            if (!cap->meta.t0_samples.known()) {
                cap->meta.t0_samples.set(0.0, Src::Default);
                cap->notes.push_back("Range zero is assumed to be sample 0 (the capture starts at the transmit instant). If the trigger is elsewhere, enter the range-zero sample; ranges shift by a constant.");
            }
        }
        ProcResult r = analyze(*cap, opt);
        o.data = makeAnalysisData(cap, e, r, opt);
    } catch (const std::exception& ex) {
        o.err = QString::fromUtf8(ex.what());
    }
    return o;
}

QString fmtNum(double v) {
    const double a = std::fabs(v);
    if (a == 0.0) return "0";
    const char* pre = ""; double sc = 1.0;
    if (a >= 1e9) { pre = "G"; sc = 1e-9; } else if (a >= 1e6) { pre = "M"; sc = 1e-6; } else if (a >= 1e3) { pre = "k"; sc = 1e-3; }
    else if (a >= 1.0) { } else if (a >= 1e-3) { pre = "m"; sc = 1e3; } else if (a >= 1e-6) { pre = "u"; sc = 1e6; } else { pre = "n"; sc = 1e9; }
    return QString::number(v * sc, 'g', 9) + pre;
}

QTableWidget* makeTable(const QStringList& heads) {
    auto* t = new QTableWidget(0, heads.size());
    t->setHorizontalHeaderLabels(heads);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionBehavior(QAbstractItemView::SelectRows);
    t->verticalHeader()->setVisible(false);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    return t;
}

void addRow(QTableWidget* t, const QStringList& cells) {
    const int r = t->rowCount();
    t->insertRow(r);
    for (int c = 0; c < cells.size(); ++c) {
        auto* it = new QTableWidgetItem(cells[c]);
        if (c > 0 && c < cells.size() - 1) it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        t->setItem(r, c, it);
    }
}

}  // namespace

SigMainWindow::SigMainWindow() {
    setWindowTitle(QString("SigAn %1 - radar signal analyser").arg(SIGAN_VERSION));
    setAcceptDrops(true);
    buildUi();
    buildMenus();
    QSettings s;
    formatHint_ = s.value("formatHint").toString();
    const int fi = fmtBox_->findText(formatHint_.isEmpty() ? QString("auto") : formatHint_);
    if (fi >= 0) fmtBox_->setCurrentIndex(fi);
    statusBar()->showMessage("Open a capture (File > Open, Ctrl+O) or drop a file on this window.");
}

void SigMainWindow::buildUi() {
    auto* split = new QSplitter(Qt::Horizontal);
    setCentralWidget(split);

    // ---------------- left panel ----------------
    left_ = new QWidget;
    auto* lv = new QVBoxLayout(left_);
    auto* cap = new QGroupBox("Capture");
    auto* cl = new QVBoxLayout(cap);
    fileLabel_ = new QLabel("no file");
    fileLabel_->setWordWrap(true);
    auto* openBtn = new QPushButton("Open...");
    connect(openBtn, &QPushButton::clicked, this, [this] { chooseFile(); });
    fmtBox_ = new QComboBox;
    fmtBox_->addItems({"auto", "cf32", "ci16", "cu8", "ci8", "rf32", "ri16", "ri8"});
    fmtBox_->setToolTip("Sample format for headerless binary files (ignored when the file describes itself)");
    auto* fr = new QHBoxLayout;
    fr->addWidget(new QLabel("Raw format:"));
    fr->addWidget(fmtBox_, 1);
    cl->addWidget(fileLabel_);
    cl->addWidget(openBtn);
    cl->addLayout(fr);
    lv->addWidget(cap);

    auto* par = new QGroupBox("Signal parameters");
    auto* pg = new QFormLayout(par);
    for (int i = 0; i < kParams; ++i) {
        edit_[i] = new QLineEdit;
        edit_[i]->setToolTip(QString(kInfo[i].tip) + ". Accepts suffixes k, M, G, m, u, n (for example 10M, 200u).");
        badge_[i] = new QLabel("unknown");
        badge_[i]->setMinimumWidth(110);
        auto* row = new QHBoxLayout;
        row->addWidget(edit_[i], 1);
        row->addWidget(badge_[i]);
        pg->addRow(kInfo[i].label, row);
    }
    wfBox_ = new QComboBox;
    wfBox_->addItems({"Auto-detect", "CW", "Pulse", "LFM", "Barker", "Frank"});
    wfBadge_ = new QLabel("unknown");
    auto* wrow = new QHBoxLayout;
    wrow->addWidget(wfBox_, 1);
    wrow->addWidget(wfBadge_);
    pg->addRow("Waveform", wrow);
    lv->addWidget(par);

    attention_ = new QLabel;
    attention_->setWordWrap(true);
    lv->addWidget(attention_);

    auto* proc = new QGroupBox("Processing");
    auto* pf = new QFormLayout(proc);
    winBox_ = new QComboBox;
    winBox_->addItems({"none", "hamming", "hann"});
    winBox_->setToolTip("Taper on the matched-filter replica: lower range sidelobes, small SNR loss");
    pfaBox_ = new QComboBox;
    rdPfaBox_ = new QComboBox;
    for (const char* v : {"1e-3", "1e-4", "1e-5", "1e-6", "1e-7", "1e-8", "1e-9"}) { pfaBox_->addItem(v); rdPfaBox_->addItem(v); }
    pfaBox_->setCurrentText("1e-6");
    rdPfaBox_->setCurrentText("1e-6");
    thrSpin_ = new QDoubleSpinBox;
    thrSpin_->setRange(0.0, 60.0);
    thrSpin_->setValue(0.0);
    thrSpin_->setSuffix(" dB");
    thrSpin_->setSpecialValueText("auto");
    thrSpin_->setToolTip("Peak detection threshold above the noise floor (auto = 12 dB single pulse, 9 dB for 4+ pulses)");
    maxPulses_ = new QSpinBox;
    maxPulses_->setRange(1, 100000);
    maxPulses_->setValue(1024);
    pf->addRow("MF window", winBox_);
    pf->addRow("CFAR Pfa (1-D)", pfaBox_);
    pf->addRow("CFAR Pfa (2-D)", rdPfaBox_);
    pf->addRow("Peak threshold", thrSpin_);
    pf->addRow("Max pulses", maxPulses_);
    lv->addWidget(proc);

    analyseBtn_ = new QPushButton("Analyse again");
    analyseBtn_->setToolTip("Apply the edited values and window settings (Ctrl+Return)");
    analyseBtn_->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return));
    connect(analyseBtn_, &QPushButton::clicked, this, [this] { onAnalyseClicked(); });
    lv->addWidget(analyseBtn_);
    lv->addStretch(1);

    auto* scroll = new QScrollArea;
    scroll->setWidget(left_);
    scroll->setWidgetResizable(true);
    scroll->setMinimumWidth(500);
    scroll->setMaximumWidth(600);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    split->addWidget(scroll);

    // ---------------- right: tabs ----------------
    tabs_ = new QTabWidget;
    split->addWidget(tabs_);
    split->setStretchFactor(1, 1);

    // overview
    auto* ov = new QWidget;
    auto* ovl = new QVBoxLayout(ov);
    summary_ = new QLabel("No analysis yet.");
    summary_->setWordWrap(true);
    summary_->setTextFormat(Qt::RichText);
    ovl->addWidget(summary_);
    ovl->addWidget(new QLabel("<b>Range-profile peaks</b>"));
    peakTable_ = makeTable({"#", "Range [m]", "Range [km]", "Bin (refined)", "SNR [dB]", "Note"});
    peakTable_->setMaximumHeight(210);
    ovl->addWidget(peakTable_);
    ovl->addWidget(new QLabel("<b>Range-Doppler detections</b>"));
    rdTable_ = makeTable({"#", "Range [m]", "Doppler [Hz]", "Velocity [m/s]", "SNR [dB]"});
    rdTable_->setMaximumHeight(210);
    ovl->addWidget(rdTable_);
    ovl->addWidget(new QLabel("<b>What was assumed or could not be done</b>"));
    notes_ = new QListWidget;
    notes_->setWordWrap(true);
    ovl->addWidget(notes_, 1);
    tabs_->addTab(ov, "Overview");

    // time
    auto* tp = new QWidget;
    auto* tl = new QVBoxLayout(tp);
    timeIq_ = new SeriesPlot;
    timePwr_ = new SeriesPlot;
    tl->addWidget(timeIq_, 1);
    tl->addWidget(timePwr_, 1);
    tabs_->addTab(tp, "Time domain");

    spec_ = new SeriesPlot;
    tabs_->addTab(spec_, "Spectrum");
    prof_ = new SeriesPlot;
    tabs_->addTab(prof_, "Range profile");

    rdPage_ = new QWidget;
    auto* rl = new QVBoxLayout(rdPage_);
    rd_ = new RdPlot;
    rdNote_ = new QLabel;
    rdNote_->setWordWrap(true);
    rl->addWidget(rd_, 1);
    rl->addWidget(rdNote_);
    tabs_->addTab(rdPage_, "Range-Doppler");
    connect(rd_, &RdPlot::cursorInfo, this, [this](const QString& s) { statusBar()->showMessage(s); });

    auto* trp = new QWidget;
    auto* trl = new QVBoxLayout(trp);
    trl->addWidget(new QLabel("<b>Tracks</b> (live mode: confirmed after 3 hits in 5 updates, dropped after 5 misses)"));
    trackTable_ = makeTable({"ID", "State", "Range [m]", "Velocity [m/s]", "SNR [dB]", "Hits", "Misses"});
    trl->addWidget(trackTable_, 1);
    tabs_->addTab(trp, "Tracks");

    liveTimer_ = new QTimer(this);
    connect(liveTimer_, &QTimer::timeout, this, [this] { pollLive(); });

    progress_ = new QProgressBar;
    progress_->setRange(0, 0);
    progress_->setMaximumWidth(160);
    progress_->hide();
    statusBar()->addPermanentWidget(progress_);
    liveStatus_ = new QLabel;
    liveStatus_->setTextFormat(Qt::RichText);
    statusBar()->addPermanentWidget(liveStatus_);
}

void SigMainWindow::buildMenus() {
    auto* f = menuBar()->addMenu("&File");
    auto* a = f->addAction("&Open capture...", this, [this] { chooseFile(); });
    a->setShortcut(QKeySequence::Open);
    f->addAction("Open &session...", this, [this] { openSession(); });
    f->addAction("&Save session...", this, [this] { saveSession(); });
    f->addSeparator();
    auto* s = f->addAction("Save HTML &report...", this, [this] { saveReport(); });
    s->setShortcut(QKeySequence::Save);
    f->addSeparator();
    f->addAction("&Quit", this, [this] { close(); })->setShortcut(QKeySequence::Quit);
    buildLiveMenu();
    auto* h = menuBar()->addMenu("&Help");
    h->addAction("&About", this, [this] { about(); });
}

void SigMainWindow::about() {
    QMessageBox::about(this, "About SigAn",
                       QString("<b>SigAn %1</b><br>Radar signal analyser, companion to RadarSim.<br><br>"
                               "Loads RadarSim HDF5, bin+JSON, SigMF, CSV and raw I/Q captures, estimates what the file does not say, "
                               "and reports ranges, velocities and detections.<br><br>GVB Tech Solutions")
                           .arg(SIGAN_VERSION));
}

// ---------------------------------------------------------------------------------------------------------------
void SigMainWindow::setBusy(bool busy, const QString& msg) {
    busy_ = busy;
    left_->setEnabled(!busy);
    progress_->setVisible(busy);
    if (!msg.isEmpty()) statusBar()->showMessage(msg);
}

void SigMainWindow::fail(const QString& msg) {
    setBusy(false);
    statusBar()->showMessage("Failed: " + msg);
    QMessageBox::warning(this, "SigAn", msg);
}

void SigMainWindow::dragEnterEvent(QDragEnterEvent* e) {
    if (e->mimeData()->hasUrls() && !busy_) e->acceptProposedAction();
}

void SigMainWindow::dropEvent(QDropEvent* e) {
    const auto urls = e->mimeData()->urls();
    if (!urls.isEmpty() && urls[0].isLocalFile()) openPath(urls[0].toLocalFile());
}

void SigMainWindow::closeEvent(QCloseEvent* e) {
    QSettings s;
    s.setValue("formatHint", fmtBox_->currentText());
    stopLive();
    e->accept();
}

void SigMainWindow::chooseFile() {
    if (busy_) return;
    QSettings s;
    const QString dir = s.value("lastDir", QDir::homePath()).toString();
    const QString p = QFileDialog::getOpenFileName(
        this, "Open capture", dir,
        "Radar captures (*.h5 *.hdf5 *.bin *.iq *.cfile *.raw *.sigmf-meta *.sigmf-data *.csv);;All files (*)");
    if (!p.isEmpty()) {
        s.setValue("lastDir", QFileInfo(p).absolutePath());
        openPath(p);
    }
}

void SigMainWindow::openPath(const QString& path) {
    if (busy_) return;
    if (live_) stopLive();
    user_ = Meta{};
    if (havePending_) { user_ = pendingUser_; havePending_ = false; }
    startLoad(path);
}

void SigMainWindow::startLoad(const QString& path) {
    path_ = path;
    formatHint_ = fmtBox_->currentText() == "auto" ? QString() : fmtBox_->currentText();
    setBusy(true, "Loading " + QFileInfo(path).fileName() + " ...");
    auto out = std::make_shared<LoadOut>();
    const QString p = path, fmt = formatHint_;
    QThread* t = QThread::create([out, p, fmt] { *out = doLoad(p, fmt); });
    connect(t, &QThread::finished, this, [this, out, t] {
        t->deleteLater();
        if (!out->err.isEmpty()) { fail(out->err); return; }
        cap_ = out->cap;
        base_ = cap_->meta;
        loaderNotes_ = cap_->notes;
        if (!(user_.fs.known() || base_.fs.known())) {
            bool ok = false;
            double fs = 0.0;
            while (!ok) {
                const QString txt = QInputDialog::getText(
                    this, "Sample rate needed",
                    "The file does not contain the sample rate.\nEnter it in Hz (suffixes allowed, e.g. 1M, 10M, 25M, 100M):",
                    QLineEdit::Normal, "10M", &ok);
                if (!ok) { setBusy(false, "Cancelled: the sample rate is required."); return; }
                ok = parse_value(txt.toStdString(), fs) && fs > 0.0;
                if (!ok) QMessageBox::information(this, "SigAn", "That is not a valid number. Examples: 10M, 2.5e6");
            }
            user_.fs.set(fs, Src::User);
        }
        fileLabel_->setText(QString("%1\n%2, %3 MB").arg(QFileInfo(path_).fileName(), QString::fromStdString(cap_->format)).arg(cap_->file_mb, 0, 'f', 2));
        startRun(true);
    });
    t->start();
}

sigan::ProcOptions SigMainWindow::currentOptions() const {
    ProcOptions o;
    o.pfa = pfaBox_->currentText().toDouble();
    o.rd_pfa = rdPfaBox_->currentText().toDouble();
    o.peak_thr_db = thrSpin_->value() > 0.0 ? thrSpin_->value() : -1.0;
    o.max_pulses = static_cast<std::size_t>(maxPulses_->value());
    const QString w = winBox_->currentText();
    o.mf_window = w == "hamming" ? radar::MfWeighting::Hamming : w == "hann" ? radar::MfWeighting::Hann : radar::MfWeighting::None;
    return o;
}

void SigMainWindow::startRun(bool) {
    if (!cap_) return;
    setBusy(true, "Analysing ...");
    auto out = std::make_shared<RunOut>();
    const auto cap = cap_;
    const Meta base = base_, user = user_;
    const auto notes = loaderNotes_;
    const ProcOptions opt = currentOptions();
    QThread* t = QThread::create([out, cap, base, user, notes, opt] { *out = doRun(cap, base, user, notes, opt); });
    connect(t, &QThread::finished, this, [this, out, t] {
        t->deleteLater();
        if (!out->err.isEmpty()) {
            if (data_) showMeta(cap_->meta);
            fail(out->err);
            return;
        }
        data_ = out->data;
        showResult(data_);
        setBusy(false, "Done.");
    });
    t->start();
}

void SigMainWindow::collectOverrides(bool& ok) {
    ok = true;
    for (int i = 0; i < kParams; ++i) {
        const QString txt = edit_[i]->text().trimmed();
        if (txt == shown_[i]) continue;   // untouched
        Field<double>* fd = nullptr;
        Field<int>* fi = nullptr;
        switch (i) {
            case Fs: fd = &user_.fs; break;
            case Fc: fd = &user_.fc; break;
            case Pri: fd = &user_.pri; break;
            case Tau: fd = &user_.tau; break;
            case Bw: fd = &user_.bandwidth; break;
            case T0: fd = &user_.t0_samples; break;
            case Code: fi = &user_.code_length; break;
        }
        if (txt.isEmpty()) {   // cleared: drop the override, the file value or the estimate applies again
            if (fd) *fd = Field<double>{};
            if (fi) *fi = Field<int>{};
            continue;
        }
        double v = 0.0;
        if (!parse_value(txt.toStdString(), v) || (i != T0 && !(v > 0.0)) || (i == T0 && v < 0.0)) {
            QMessageBox::warning(this, "SigAn", QString("'%1' is not a valid value for %2.").arg(txt, kInfo[i].label));
            ok = false;
            return;
        }
        if (fd) fd->set(v, Src::User);
        if (fi) fi->set(static_cast<int>(std::lround(v)), Src::User);
    }
    static const WfKind kinds[] = {WfKind::Unknown, WfKind::CW, WfKind::Pulse, WfKind::LFM, WfKind::Barker, WfKind::Frank};
    const int wi = wfBox_->currentIndex();
    if (wi == 0) user_.waveform = Field<WfKind>{};
    else user_.waveform.set(kinds[wi], Src::User);
}

void SigMainWindow::onAnalyseClicked() {
    if (live_) {   // apply the edited values to the running engine and re-estimate
        bool ok = true;
        collectOverrides(ok);
        if (!ok) return;
        liveCfg_.user = user_;
        liveCfg_.opt = currentOptions();
        eng_.set_config(liveCfg_);
        liveMeta_ = false;
        statusBar()->showMessage("Live: new values applied, re-estimating ...", 4000);
        return;
    }
    if (busy_ || !cap_) return;
    bool ok = true;
    collectOverrides(ok);
    if (ok) startRun(false);
}

void SigMainWindow::showMeta(const Meta& m) {
    auto setRow = [&](int i, bool known, double v, Src s, bool isInt = false) {
        const QString txt = known ? (isInt ? QString::number(static_cast<long long>(std::llround(v))) : fmtNum(v)) : QString();
        edit_[i]->setText(txt);
        shown_[i] = txt;
        badge_[i]->setText(src_name(s));
        badge_[i]->setStyleSheet(QString("color:%1;").arg(srcColor(s)));
    };
    setRow(Fs, m.fs.known(), m.fs.v, m.fs.src);
    setRow(Fc, m.fc.known(), m.fc.v, m.fc.src);
    setRow(Pri, m.pri.known(), m.pri.v, m.pri.src);
    setRow(Tau, m.tau.known(), m.tau.v, m.tau.src);
    setRow(Bw, m.bandwidth.known(), m.bandwidth.v, m.bandwidth.src);
    setRow(T0, m.t0_samples.known(), m.t0_samples.v, m.t0_samples.src);
    setRow(Code, m.code_length.known(), m.code_length.v, m.code_length.src, true);
    wfBadge_->setText(QString("%1 - %2").arg(wf_name(m.waveform.v), src_name(m.waveform.src)));
    wfBadge_->setStyleSheet(QString("color:%1;").arg(srcColor(m.waveform.src)));
    static const WfKind kinds[] = {WfKind::Unknown, WfKind::CW, WfKind::Pulse, WfKind::LFM, WfKind::Barker, WfKind::Frank};
    int idx = 0;
    if (m.waveform.src == Src::User)
        for (int k = 1; k < 6; ++k) if (kinds[k] == m.waveform.v) idx = k;
    wfBox_->setCurrentIndex(idx);

    int attn = 0;
    for (Src s : {m.fs.src, m.fc.src, m.pri.src, m.tau.src, m.bandwidth.src, m.t0_samples.src, m.waveform.src})
        if (s == Src::Estimated || s == Src::Default) ++attn;
    attention_->setText(attn ? QString("<span style='color:#ffd166'>%1 value(s) were estimated or assumed (yellow / red). Check them, "
                                       "edit if you know better, then press <b>Analyse again</b>.</span>").arg(attn)
                             : QString("<span style='color:#6fe3a2'>All values come from the file or from you.</span>"));
}

QString SigMainWindow::summaryHtml(const AnalysisData& d) const {
    const auto& m = d.cap->meta;
    const auto& r = d.res;
    QString s = QString("<b>%1</b> &middot; %2 &middot; %3 MB<br>").arg(QFileInfo(path_).fileName().toHtmlEscaped(),
                                                                         QString::fromStdString(d.cap->format)).arg(d.cap->file_mb, 0, 'f', 2);
    if (m.waveform.known())
        s += QString("Waveform: <b>%1</b>%2<br>").arg(wf_name(m.waveform.v), d.est.class_detail.empty() ? QString()
                                                      : QString(" (%1)").arg(QString::fromStdString(d.est.class_detail)));
    if (!r.peaks.empty() && r.K > 0)
        s += QString("Strongest return: <b>%1</b> at <b>%2 dB</b> above the floor (%3 pulse(s) integrated)<br>")
                 .arg(QString::fromStdString(fmt_si(r.peaks[0].range_m, "m"))).arg(r.peaks[0].snr_db, 0, 'f', 1).arg(r.K);
    if (!r.rd_dets.empty()) {
        const auto& x = r.rd_dets[0];
        s += QString("Best range-Doppler detection: <b>%1</b>, Doppler <b>%2</b>").arg(QString::fromStdString(fmt_si(x.range_m, "m")),
                                                                                       QString::fromStdString(fmt_si(x.doppler_hz, "Hz")));
        if (!std::isnan(x.velocity_mps)) s += QString(", velocity <b>%1 m/s</b> (+ = closing)").arg(x.velocity_mps, 0, 'f', 3);
        s += "<br>";
    }
    if (!r.signal_present) s += "<b>No signal found.</b><br>";
    if (d.cap->truth.present)
        s += QString("<span style='color:#8cc4ff'>RadarSim stored truth: range %1 m, velocity %2 m/s</span><br>")
                 .arg(d.cap->truth.range_m, 0, 'f', 2).arg(d.cap->truth.velocity_mps, 0, 'f', 3);
    return s;
}

void SigMainWindow::showResult(const std::shared_ptr<AnalysisData>& d) {
    const auto& m = d->cap->meta;
    const auto& r = d->res;
    for (auto* p : {timeIq_, timePwr_, spec_, prof_}) p->setKeepView(live_);
    rd_->setKeepView(live_);
    if (!live_ || !liveMeta_) { showMeta(m); liveMeta_ = live_; }   // live: do not overwrite what the user is typing
    summary_->setText(summaryHtml(*d));

    peakTable_->setRowCount(0);
    int k = 1;
    for (const auto& p : r.peaks)
        addRow(peakTable_, {QString::number(k++), QString::number(p.range_m, 'f', 3), QString::number(p.range_m / 1e3, 'f', 4),
                            QString::number(p.bin_refined, 'f', 3), QString::number(p.snr_db, 'f', 1),
                            !p.above_threshold ? "below threshold" : p.sidelobe ? "probable sidelobe" : ""});
    rdTable_->setRowCount(0);
    k = 1;
    for (const auto& x : r.rd_dets)
        addRow(rdTable_, {QString::number(k++), QString::number(x.range_m, 'f', 3), QString::number(x.doppler_hz, 'f', 2),
                          std::isnan(x.velocity_mps) ? QString("n/a") : QString::number(x.velocity_mps, 'f', 3), QString::number(x.snr_db, 'f', 1)});
    notes_->clear();
    for (const auto& n : d->cap->notes) notes_->addItem(QString::fromStdString(n));
    for (const auto& n : r.notes) notes_->addItem(QString::fromStdString(n));
    if (!r.replica_source.empty()) notes_->addItem("Matched-filter replica: " + QString::fromStdString(r.replica_source));

    const double fs = d->fs;
    auto keep = std::static_pointer_cast<const void>(std::shared_ptr<const AnalysisData>(d));

    // time domain
    const std::size_t N = d->cap->rx.size();
    if (N >= 2) {
        const double tot = static_cast<double>(N) / fs;
        const double sc = tot >= 1.0 ? 1.0 : tot >= 1e-3 ? 1e3 : 1e6;
        const QString un = tot >= 1.0 ? "s" : tot >= 1e-3 ? "ms" : "us";
        timeIq_->setSeries(keep, {{&d->iq_i, QColor(79, 195, 247), 1.0, "I"}, {&d->iq_q, QColor(255, 167, 38), 1.0, "Q"}}, 0.0, 1.0 / fs, sc,
                           "Time [" + un + "]", "Amplitude [sqrt(W)]");
        timePwr_->setSeries(keep, {{&d->pwr_db, QColor(129, 199, 132), 1.0, "power"}}, 0.0, 1.0 / fs, sc, "Time [" + un + "]", "Power [dB re peak]");
        std::vector<std::pair<double, QString>> mk;
        for (const auto& p : d->est.pulses) { if (mk.size() >= 60) break; mk.emplace_back(p.start / fs * sc, QString()); }
        timePwr_->setMarkers(mk);
    } else {
        timeIq_->clearSeries();
        timePwr_->clearSeries();
        timePwr_->setMarkers({});
    }

    // spectrum
    if (d->psd.size() >= 2) {
        const std::size_t L = r.psd_db.size();
        const bool mhz = fs >= 2e6;
        spec_->setSeries(keep, {{&d->psd, QColor(155, 229, 100), 1.0, "PSD"}}, -fs / 2.0, fs / static_cast<double>(L), mhz ? 1e-6 : 1e-3,
                         mhz ? "Frequency [MHz]" : "Frequency [kHz]", "Power density [dB re peak]");
    } else {
        spec_->clearSeries();
    }

    // range profile
    std::vector<std::pair<double, QString>> pm;
    if (d->profI.size() >= 2) {
        const double binM = radar::kSpeedOfLight / (2.0 * fs);
        std::vector<SeriesTrace> tr;
        if (d->prof1.size() >= 2) tr.push_back({&d->prof1, QColor(91, 139, 176), 1.0, "pulse 1"});
        tr.push_back({&d->profI, QColor(79, 195, 247), 1.0, r.K > 1 ? QString("%1 pulses integrated").arg(r.K) : QString("pulse 1")});
        if (d->thr.size() >= 2) tr.push_back({&d->thr, QColor(255, 112, 67), 1.0, "CFAR threshold (pulse 1)"});
        prof_->setSeries(keep, tr, -d->t0 * binM, binM, 1e-3, "Range [km]", "dB above noise floor");
        for (const auto& p : r.peaks)
            if (p.above_threshold && !p.sidelobe && pm.size() < 8)
                pm.emplace_back(p.range_m / 1e3, QString("%1 km").arg(p.range_m / 1e3, 0, 'f', 3));
        prof_->setMarkers(pm);
    } else {
        prof_->clearSeries();
        prof_->setMarkers({});
    }

    // range-Doppler
    if (d->rd) {
        rd_->setData(d->rd);
        QString note = QString("%1 pulses, Doppler bin %2 Hz.").arg(r.rd_pulses).arg(r.doppler_res_hz, 0, 'f', 2);
        if (!(m.fc.known() && m.fc.v > 0.0))
            note += " <span style='color:#ff9a8a'>Carrier unknown: the velocity axis and readout assume 10 GHz and are NOT valid. Enter the carrier and analyse again.</span>";
        rdNote_->setText(note);
        tabs_->setTabEnabled(4, true);
    } else {
        rdNote_->setText("No range-Doppler map for this capture (it needs a pulsed signal with at least 4 pulses).");
        tabs_->setTabEnabled(4, false);
    }
    if (!live_) tabs_->setCurrentIndex(qEnvironmentVariableIntValue("SIGAN_TAB"));   // SIGAN_TAB=n opens tab n (testing aid)
}

// ---------------------------------------------------------------------------------------------------------------
std::vector<std::pair<QString, QImage>> SigMainWindow::grabPlots() {
    std::vector<std::pair<QString, QImage>> out;
    const int keep = tabs_->currentIndex();
    struct Item { int tab; QOpenGLWidget* w; QString name; };
    std::vector<Item> items = {{1, timeIq_, "Time domain: I/Q"}, {1, timePwr_, "Time domain: power"}, {2, spec_, "Spectrum"},
                               {3, prof_, "Range profile"}, {4, rd_, "Range-Doppler map"}};
    for (const auto& it : items) {
        if (!tabs_->isTabEnabled(it.tab)) continue;
        tabs_->setCurrentIndex(it.tab);
        QApplication::processEvents(QEventLoop::AllEvents, 100);
        QApplication::processEvents(QEventLoop::AllEvents, 100);
        QImage img = it.w->grabFramebuffer();
        if (!img.isNull()) out.emplace_back(it.name, img);
    }
    tabs_->setCurrentIndex(keep);
    return out;
}

void SigMainWindow::saveReport() {
    if (!data_) { QMessageBox::information(this, "SigAn", "Analyse a capture first."); return; }
    QSettings s;
    const QString def = QDir(s.value("lastDir", QDir::homePath()).toString()).filePath(QFileInfo(path_).completeBaseName() + ".report.html");
    const QString p = QFileDialog::getSaveFileName(this, "Save HTML report", def, "HTML (*.html)");
    if (p.isEmpty()) return;
    try {
        std::string html = build_report(*data_->cap, data_->est, data_->res, data_->opt);
        QString shots;
        for (const auto& [name, img] : grabPlots()) {
            QByteArray png;
            QBuffer buf(&png);
            buf.open(QIODevice::WriteOnly);
            img.save(&buf, "PNG");
            shots += QString("<h3 style=\"color:#9fd3ff\">%1</h3><img style=\"width:100%;border:1px solid #222b36;border-radius:6px\" "
                             "src=\"data:image/png;base64,%2\"/>").arg(name.toHtmlEscaped(), QString::fromLatin1(png.toBase64()));
        }
        if (!shots.isEmpty()) {
            const std::string tail = "</div></body></html>";
            const std::size_t pos = html.rfind(tail);
            const std::string block = "<h2>Analyser window screenshots</h2>" + shots.toStdString();
            if (pos != std::string::npos) html.insert(pos, block);
        }
        std::ofstream f(p.toStdString(), std::ios::binary);
        if (!f) throw std::runtime_error("cannot write " + p.toStdString());
        f << html;
        statusBar()->showMessage("Report saved: " + p);
    } catch (const std::exception& e) {
        QMessageBox::warning(this, "SigAn", QString("Could not save the report: %1").arg(e.what()));
    }
}

// ---------------------------------------------------------------------------------------------------------------
void SigMainWindow::saveSession() {
    if (path_.isEmpty()) { QMessageBox::information(this, "SigAn", "Open a capture first."); return; }
    const QString p = QFileDialog::getSaveFileName(this, "Save session", QFileInfo(path_).completeBaseName() + ".sigan", "SigAn session (*.sigan)");
    if (p.isEmpty()) return;
    QJsonObject o, ov;
    o["version"] = 1;
    o["file"] = path_;
    o["format_hint"] = fmtBox_->currentText();
    auto put = [&](const char* k, const Field<double>& f) { if (f.src == Src::User) ov[k] = f.v; };
    put("fs", user_.fs); put("fc", user_.fc); put("pri", user_.pri); put("tau", user_.tau); put("bandwidth", user_.bandwidth); put("t0", user_.t0_samples);
    if (user_.code_length.src == Src::User) ov["code_length"] = user_.code_length.v;
    if (user_.waveform.src == Src::User) ov["waveform"] = static_cast<int>(user_.waveform.v);
    o["overrides"] = ov;
    QJsonObject op;
    op["window"] = winBox_->currentText();
    op["pfa"] = pfaBox_->currentText();
    op["rd_pfa"] = rdPfaBox_->currentText();
    op["peak_db"] = thrSpin_->value();
    op["max_pulses"] = maxPulses_->value();
    o["options"] = op;
    QFile f(p);
    if (!f.open(QIODevice::WriteOnly)) { QMessageBox::warning(this, "SigAn", "Cannot write " + p); return; }
    f.write(QJsonDocument(o).toJson());
    statusBar()->showMessage("Session saved: " + p);
}

void SigMainWindow::openSession() {
    if (busy_) return;
    QSettings s;
    const QString p = QFileDialog::getOpenFileName(this, "Open session", s.value("lastDir", QDir::homePath()).toString(), "SigAn session (*.sigan)");
    if (p.isEmpty()) return;
    QFile f(p);
    if (!f.open(QIODevice::ReadOnly)) { QMessageBox::warning(this, "SigAn", "Cannot read " + p); return; }
    const QJsonObject o = QJsonDocument::fromJson(f.readAll()).object();
    const QString file = o["file"].toString();
    if (file.isEmpty() || !QFileInfo::exists(file)) { QMessageBox::warning(this, "SigAn", "The capture in this session was not found:\n" + file); return; }
    const QJsonObject ov = o["overrides"].toObject(), op = o["options"].toObject();
    pendingUser_ = Meta{};
    auto get = [&](const char* k, Field<double>& f2) { if (ov.contains(k)) f2.set(ov[k].toDouble(), Src::User); };
    get("fs", pendingUser_.fs); get("fc", pendingUser_.fc); get("pri", pendingUser_.pri); get("tau", pendingUser_.tau);
    get("bandwidth", pendingUser_.bandwidth); get("t0", pendingUser_.t0_samples);
    if (ov.contains("code_length")) pendingUser_.code_length.set(ov["code_length"].toInt(), Src::User);
    if (ov.contains("waveform")) pendingUser_.waveform.set(static_cast<WfKind>(ov["waveform"].toInt()), Src::User);
    havePending_ = true;
    const int fi = fmtBox_->findText(o["format_hint"].toString());
    if (fi >= 0) fmtBox_->setCurrentIndex(fi);
    if (op.contains("window")) winBox_->setCurrentText(op["window"].toString());
    if (op.contains("pfa")) pfaBox_->setCurrentText(op["pfa"].toString());
    if (op.contains("rd_pfa")) rdPfaBox_->setCurrentText(op["rd_pfa"].toString());
    if (op.contains("peak_db")) thrSpin_->setValue(op["peak_db"].toDouble());
    if (op.contains("max_pulses")) maxPulses_->setValue(op["max_pulses"].toInt());
    openPath(file);
}

// ---------------------------------------------------------------------------------------------------------------
// Live mode
void SigMainWindow::buildLiveMenu() {
    auto* m = menuBar()->addMenu("&Live");
    auto* c = m->addAction("&Connect...", this, [this] { connectLive(); });
    c->setShortcut(QKeySequence("Ctrl+L"));
    actStop_ = m->addAction("&Stop", this, [this] { stopLive(); });
    actStop_->setEnabled(false);
    actPause_ = m->addAction("&Pause display");
    actPause_->setCheckable(true);
    actPause_->setShortcut(QKeySequence("Space"));
    m->addSeparator();
    m->addAction("&Re-estimate parameters", this, [this] { if (live_) { eng_.relock(); liveMeta_ = false; } });
    m->addAction("Reset &tracks", this, [this] { if (live_) eng_.reset_tracks(); });
    if (qEnvironmentVariable("SIGAN_LIVE") == "sim")   // testing aid: start the simulator on launch
        QTimer::singleShot(300, this, [this] {
            sigan::live::SourceSpec sp;
            sp.sim.scenario = qEnvironmentVariableIntValue("SIGAN_LIVE_SCENARIO");
            sp.sim.interval_ms = 150;
            startLiveWith(sp, 10e9);
        });
}

void SigMainWindow::offerConnect() { connectLive(); }

void SigMainWindow::connectLive() {
    if (busy_) return;
    LiveDialog dlg(this);
    if (dlg.exec() != QDialog::Accepted) return;
    startLiveWith(dlg.spec(), dlg.fc());
}

void SigMainWindow::startLiveWith(const sigan::live::SourceSpec& spec, double fc) {
    stopLive();
    user_ = Meta{};
    if (fc > 0.0) user_.fc.set(fc, Src::User);
    cap_.reset();
    data_.reset();
    liveCfg_ = sigan::live::LiveConfig{};
    liveCfg_.user = user_;
    liveCfg_.opt = currentOptions();
    liveCfg_.window_pulses = 64;
    liveCfg_.min_update_ms = 100;
    path_ = "live";
    lastNo_ = 0;
    liveMeta_ = false;
    live_ = true;
    eng_.start(sigan::live::make_source(spec), liveCfg_);
    actStop_->setEnabled(true);
    liveTimer_->start(80);
    fileLabel_->setText("LIVE source");
    tabs_->setCurrentIndex(qEnvironmentVariableIntValue("SIGAN_TAB"));   // testing aid
    statusBar()->showMessage("Connecting ...");
}

void SigMainWindow::stopLive() {
    if (!live_) return;
    liveTimer_->stop();
    eng_.stop();
    live_ = false;
    actStop_->setEnabled(false);
    actPause_->setChecked(false);
    liveStatus_->clear();
    statusBar()->showMessage("Live stopped. The last frame is kept: you can save the report or the session.", 6000);
}

void SigMainWindow::pollLive() {
    const auto st = eng_.status();
    if (st.state == sigan::live::LiveStatus::Failed) {
        const QString e = QString::fromStdString(st.error);
        stopLive();
        QMessageBox::warning(this, "SigAn live", "The live source stopped:\n\n" + e);
        return;
    }
    liveStatus_->setText(QString("<b style='color:%1'>LIVE</b> %2 | %3 fps | analysis %4 ms | dropped %5 | %6")
                             .arg(st.state == sigan::live::LiveStatus::Running ? "#66bb6a" : "#ffa726")
                             .arg(QString::fromStdString(st.source_name))
                             .arg(st.fps, 0, 'f', 1).arg(st.proc_ms, 0, 'f', 0).arg(st.dropped)
                             .arg(st.locked ? "parameters locked" : "estimating"));
    std::shared_ptr<const sigan::live::LiveFrame> f;
    if (!eng_.poll(f, lastNo_)) return;
    if (lastNo_ == 1) statusBar()->clearMessage();
    if (actPause_->isChecked()) return;
    cap_ = f->cap;
    base_ = cap_->meta;
    sigan::ProcOptions o = liveCfg_.opt;
    o.max_pulses = liveCfg_.window_pulses;
    data_ = makeAnalysisData(f->cap, f->est, f->res, o);
    showResult(data_);
    updateTracks(*f);
}

void SigMainWindow::updateTracks(const sigan::live::LiveFrame& f) {
    trackTable_->setRowCount(0);
    for (const auto& t : f.tracks)
        addRow(trackTable_, {QString::number(t.id), t.confirmed ? "confirmed" : "tentative", QString::number(t.range_m, 'f', 1),
                             t.has_vel ? QString::number(t.vel_mps, 'f', 2) : QString("n/a"), QString::number(t.snr_db, 'f', 1),
                             QString::number(t.hits), QString::number(t.misses)});
}
