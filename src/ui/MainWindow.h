#pragma once
#include <QMainWindow>
#include <QMap>
#include "core/AppConfig.h"
#include "core/StateStore.h"
#include "VideoWidget.h"
#include "core/MatchPolicy.h"
class QLineEdit; class QSpinBox; class QComboBox; class QLabel; class QPushButton; class QCheckBox; class QPlainTextEdit; class QGroupBox;
namespace rm {
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    void setConfig(const AppConfig& config);
    AppConfig config() const;
    void setRunning(bool running);
    void setMqttStatus(bool ready, const QString& text);
    void refreshState(const StateStore& store, qint64 nowMs);
    void setVideo(const QImage& image, bool stale, const QString& text, quint64 decoded, quint64 dropped, quint64 packets);
    void appendLog(const QString& text);
    void setInputEnabled(bool enabled);
    void setOperationAccess(const OperationAccess& access);
    VideoWidget* videoWidget() const { return video_; }
signals:
    void connectRequested();
    void disconnectRequested();
    void commonRequested(quint32 type, quint32 parameter);
    void performanceRequested(quint32 shooter, quint32 chassis);
    void customRequested(const QByteArray& data);
    void inputRequested(bool enabled);
private:
    void applyMode();
    void applyCompetition();
    void resizeEvent(QResizeEvent* event) override;
    QLineEdit *host_, *bind_, *custom_;
    QSpinBox *mqttPort_, *udpPort_, *amount_;
    QComboBox *mode_, *robot_, *command_, *shooter_, *chassis_, *competition_, *penaltyHandling_;
    QLabel *mqttStatus_, *videoStatus_, *feedback_, *metrics_;
    QPushButton *connect_, *disconnect_, *sendCommon_, *sendPerformance_, *sendCustom_;
    QCheckBox* input_;
    QPlainTextEdit* log_;
    QGroupBox* connectionGroup_;
    VideoWidget* video_;
    QMap<QString,QLabel*> values_;
    bool running_ = false;
    AppConfig initialConfig_;
    bool mqttReady_ = false;
    OperationAccess access_;
    QLabel *ruleStatus_ = nullptr, *penaltyOverlay_ = nullptr;
};
}

