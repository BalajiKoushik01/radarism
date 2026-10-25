#pragma once
#include <QMainWindow>
#include <QString>
#include <array>
#include <memory>
#include "AnalysisData.h"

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
class QOpenGLWidget;
class SeriesPlot;
class RdPlot;

class SigMainWindow : public QMainWindow {
    Q_OBJECT
public:
    SigMainWindow();
    void openPath(const QString& path);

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
};
