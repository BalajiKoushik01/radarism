#pragma once
#include <QMainWindow>
#include <QString>
#include <array>
#include <memory>
#include "AnalysisData.h"
#include "sigan/live/engine.hpp"
#include "sigan/live/source_spec.hpp"

class QTabWidget;
class QLabel;
class QLineEdit;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;
class QPushButton;
class QTableWidget;
class QListWidget;
class QProgressBar;
class QWidget;
class QTimer;
class QAction;
class QOpenGLWidget;
class SeriesPlot;
class RdPlot;

class SigMainWindow : public QMainWindow {
    Q_OBJECT
public:
    SigMainWindow();
    void openPath(const QString& path);
    void offerConnect();   // shows the connect / test dialog

protected:
    void dragEnterEvent(QDragEnterEvent* e) override;
    void dropEvent(QDropEvent* e) override;
    void closeEvent(QCloseEvent* e) override;

private:
    enum Param { Fs, Fc, Pri, Tau, Bw, T0, Code, kParams };

    void buildUi();
    void buildMenus();
    void chooseFile();
    void startLoad(const QString& path);
    void startRun(bool fresh);
    void onAnalyseClicked();
    void showResult(const std::shared_ptr<AnalysisData>& d);
    void showMeta(const sigan::Meta& m);
    void collectOverrides(bool& ok);
    void setBusy(bool busy, const QString& msg = QString());
    sigan::ProcOptions currentOptions() const;
    QString summaryHtml(const AnalysisData& d) const;
    void saveReport();
    void saveSession();
    void openSession();
    void about();
    std::vector<std::pair<QString, QImage>> grabPlots();
    void fail(const QString& msg);

    // live mode
    void buildLiveMenu();
    void connectLive();
    void startLiveWith(const sigan::live::SourceSpec& spec, double fc);
    void stopLive();
    void pollLive();
    void updateTracks(const sigan::live::LiveFrame& f);

    // state
    QString path_, formatHint_;
    std::shared_ptr<sigan::Capture> cap_;
    sigan::Meta base_, user_, pendingUser_;
    std::vector<std::string> loaderNotes_;
    bool havePending_ = false, busy_ = false;
    std::shared_ptr<AnalysisData> data_;
    std::array<QString, kParams> shown_;

    // widgets
    QWidget* left_ = nullptr;
    QLabel* fileLabel_ = nullptr;
    QComboBox* fmtBox_ = nullptr;
    std::array<QLineEdit*, kParams> edit_{};
    std::array<QLabel*, kParams> badge_{};
    QComboBox* wfBox_ = nullptr;
    QLabel* wfBadge_ = nullptr;
    QLabel* attention_ = nullptr;
    QComboBox* winBox_ = nullptr;
    QComboBox* pfaBox_ = nullptr;
    QComboBox* rdPfaBox_ = nullptr;
    QDoubleSpinBox* thrSpin_ = nullptr;
    QSpinBox* maxPulses_ = nullptr;
    QPushButton* analyseBtn_ = nullptr;
    QTabWidget* tabs_ = nullptr;
    QLabel* summary_ = nullptr;
    QTableWidget* peakTable_ = nullptr;
    QTableWidget* rdTable_ = nullptr;
    QListWidget* notes_ = nullptr;
    SeriesPlot* timeIq_ = nullptr;
    SeriesPlot* timePwr_ = nullptr;
    SeriesPlot* spec_ = nullptr;
    SeriesPlot* prof_ = nullptr;
    RdPlot* rd_ = nullptr;
    QWidget* rdPage_ = nullptr;
    QLabel* rdNote_ = nullptr;
    QProgressBar* progress_ = nullptr;

    // live state
    sigan::live::LiveEngine eng_;
    sigan::live::LiveConfig liveCfg_;
    QTimer* liveTimer_ = nullptr;
    QLabel* liveStatus_ = nullptr;
    QTableWidget* trackTable_ = nullptr;
    QAction* actStop_ = nullptr;
    QAction* actPause_ = nullptr;
    bool live_ = false, liveMeta_ = false;
    std::uint64_t lastNo_ = 0;
};
