#include "MainWindow.h"
#include "protocol/Topics.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QSpinBox>
#include <QComboBox>
#include <QPushButton>
#include <QCheckBox>
#include <QPlainTextEdit>
#include <QMessageBox>
#include <QDateTime>
#include <QRegularExpression>
#include <QSignalBlocker>
namespace rm {
MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("RM 自定义终端 · 2027 基础版")); resize(1280,860);
    auto* central = new QWidget(this); setCentralWidget(central); auto* root = new QVBoxLayout(central); root->setContentsMargins(20,16,20,16); root->setSpacing(12);
    auto* header = new QHBoxLayout; auto* title = new QLabel(QStringLiteral("RM  /  自定义终端")); title->setObjectName("title"); header->addWidget(title);
    auto* edition = new QLabel(QStringLiteral("2027 基础版  ·  C++ / Qt")); edition->setObjectName("muted"); header->addWidget(edition); header->addStretch();
    mqttStatus_ = new QLabel(QStringLiteral("MQTT 未连接")); mqttStatus_->setObjectName("badge"); header->addWidget(mqttStatus_); root->addLayout(header);

    connectionGroup_ = new QGroupBox(QStringLiteral("连接配置")); auto* settings = new QGridLayout(connectionGroup_);
    mode_ = new QComboBox; mode_->addItem(QStringLiteral("现场模式"),"field"); mode_->addItem(QStringLiteral("本地联调"),"local");
    host_ = new QLineEdit; bind_ = new QLineEdit; mqttPort_ = new QSpinBox; udpPort_ = new QSpinBox; mqttPort_->setRange(1,65535); udpPort_->setRange(1,65535);
    robot_ = new QComboBox;
    for (int side : {0,100}) for (int id : {1,3,4,5,6,7,8,9}) robot_->addItem(QStringLiteral("%1 %2 号").arg(side ? QStringLiteral("蓝方") : QStringLiteral("红方")).arg(id),side+id);
    const QStringList labels{QStringLiteral("运行模式"),QStringLiteral("MQTT 服务器"),QStringLiteral("MQTT 端口"),QStringLiteral("UDP 本机地址"),QStringLiteral("UDP 端口"),QStringLiteral("机器人身份")};
    QList<QWidget*> controls{mode_,host_,mqttPort_,bind_,udpPort_,robot_};
    for (int i=0;i<controls.size();++i) { settings->addWidget(new QLabel(labels[i]),0,i); settings->addWidget(controls[i],1,i); }
    connect_ = new QPushButton(QStringLiteral("连接")); connect_->setObjectName("primary"); disconnect_ = new QPushButton(QStringLiteral("断开")); disconnect_->setEnabled(false);
    settings->addWidget(connect_,1,6); settings->addWidget(disconnect_,1,7); root->addWidget(connectionGroup_);
    connect(mode_,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{applyMode();});
    connect(connect_,&QPushButton::clicked,this,&MainWindow::connectRequested); connect(disconnect_,&QPushButton::clicked,this,&MainWindow::disconnectRequested);

    auto* main = new QHBoxLayout; main->setSpacing(12); auto* videoColumn = new QVBoxLayout;
    videoStatus_ = new QLabel(QStringLiteral("图传未启动")); videoColumn->addWidget(videoStatus_); video_ = new VideoWidget; videoColumn->addWidget(video_,1);
    metrics_ = new QLabel(QStringLiteral("已解码 0 帧  ·  收包 0  ·  丢弃 0")); metrics_->setObjectName("muted"); videoColumn->addWidget(metrics_); main->addLayout(videoColumn,1);
    auto* status = new QGroupBox(QStringLiteral("比赛与机器人状态")); status->setFixedWidth(280); auto* statusLayout = new QFormLayout(status);
    const QList<QPair<QString,QString>> fields{{"stage",QStringLiteral("比赛阶段")},{"time",QStringLiteral("剩余时间")},{"pause",QStringLiteral("暂停状态")},{"id",QStringLiteral("机器人 ID")},{"health",QStringLiteral("当前血量")},{"heat",QStringLiteral("当前热量")},{"ammo",QStringLiteral("允许发弹量")},{"economy",QStringLiteral("己方经济")},{"performance",QStringLiteral("性能体系")},{"respawn",QStringLiteral("复活状态")}};
    for (const auto& pair:fields) { auto* l = new QLabel(QStringLiteral("未接入")); l->setWordWrap(true); l->setObjectName("value"); values_.insert(pair.first,l); statusLayout->addRow(pair.second,l); }
    main->addWidget(status); root->addLayout(main,1);

    auto* operations = new QGroupBox(QStringLiteral("必要操作")); auto* ops = new QGridLayout(operations);
    command_ = new QComboBox;
    const QStringList cmdLabels{QStringLiteral("兑换 17mm 发弹量"),QStringLiteral("兑换 42mm 发弹量"),QStringLiteral("确认复活"),QStringLiteral("兑换立即复活"),QStringLiteral("远程兑换发弹量"),QStringLiteral("远程兑换血量")};
    for (int i=0;i<cmdLabels.size();++i) command_->addItem(cmdLabels[i],i+1);
    amount_ = new QSpinBox; amount_->setRange(0,100000); amount_->setValue(10); amount_->setPrefix(QStringLiteral("参数 "));
    sendCommon_ = new QPushButton(QStringLiteral("发送赛事指令"));
    shooter_ = new QComboBox; shooter_->addItems({QStringLiteral("冷却优先"),QStringLiteral("爆发优先")}); chassis_ = new QComboBox; chassis_->addItems({QStringLiteral("血量优先"),QStringLiteral("功率优先")});
    sendPerformance_ = new QPushButton(QStringLiteral("选择性能体系"));
    ops->addWidget(command_,0,0); ops->addWidget(amount_,0,1); ops->addWidget(sendCommon_,0,2); ops->addWidget(shooter_,0,3); ops->addWidget(chassis_,0,4); ops->addWidget(sendPerformance_,0,5);
    custom_ = new QLineEdit; custom_->setPlaceholderText(QStringLiteral("自定义下发：十六进制字节，例如 01 02 FF（最多 60 字节）"));
    sendCustom_ = new QPushButton(QStringLiteral("发送自定义数据")); input_ = new QCheckBox(QStringLiteral("启用键鼠控制 · Esc 退出"));
    ops->addWidget(custom_,1,0,1,4); ops->addWidget(sendCustom_,1,4); ops->addWidget(input_,1,5);
    feedback_ = new QLabel(QStringLiteral("操作前确认机器人身份；MQTT 发送成功不等于业务执行成功。")); feedback_->setWordWrap(true); feedback_->setObjectName("muted"); ops->addWidget(feedback_,2,0,1,6); root->addWidget(operations);
    connect(command_,qOverload<int>(&QComboBox::currentIndexChanged),this,[this] { const int type = command_->currentData().toInt(); amount_->setEnabled(type<=2); amount_->setValue(type<=2?10:0); });
    connect(sendCommon_,&QPushButton::clicked,this,[this] {
        if (QMessageBox::question(this,QStringLiteral("发送赛事操作"),QStringLiteral("向机器人 %1 发送“%2”，参数 %3？").arg(robot_->currentData().toInt()).arg(command_->currentText()).arg(amount_->value()))==QMessageBox::Yes)
            emit commonRequested(command_->currentData().toUInt(),static_cast<quint32>(amount_->value()));
    });
    connect(sendPerformance_,&QPushButton::clicked,this,[this] {
        if (QMessageBox::question(this,QStringLiteral("选择性能体系"),QStringLiteral("向当前机器人提交 %1 / %2？").arg(shooter_->currentText(),chassis_->currentText()))==QMessageBox::Yes)
            emit performanceRequested(shooter_->currentIndex()+1,chassis_->currentIndex()+1);
    });
    connect(sendCustom_,&QPushButton::clicked,this,[this] {
        auto text = custom_->text(); text.remove(QRegularExpression("\\s"));
        if (text.isEmpty() || text.size()%2 || !QRegularExpression("^[0-9A-Fa-f]+$").match(text).hasMatch()) { appendLog(QStringLiteral("请输入完整的十六进制字节")); return; }
        emit customRequested(QByteArray::fromHex(text.toLatin1()));
    });
    connect(input_,&QCheckBox::toggled,this,[this](bool on) {
        if (on && QMessageBox::question(this,QStringLiteral("启用键鼠来源"),QStringLiteral("请确认已在裁判系统选择自定义终端为唯一键鼠来源，且机器人已实现控制超时处理。启用后鼠标和键盘交给机器人，Esc 退出。"))!=QMessageBox::Yes) { setInputEnabled(false); return; }
        emit inputRequested(on);
    });
    log_ = new QPlainTextEdit; log_->setReadOnly(true); log_->setMaximumBlockCount(200); log_->setMaximumHeight(80); log_->setPlaceholderText(QStringLiteral("连接与运行记录")); root->addWidget(log_);
    setMqttStatus(false,QStringLiteral("MQTT 未连接"));
}
void MainWindow::applyMode() {
    const bool field = mode_->currentData().toString()=="field";
    host_->setText(field?"192.168.12.1":"127.0.0.1"); bind_->setText(field?"192.168.12.2":"127.0.0.1"); mqttPort_->setValue(3333); udpPort_->setValue(3334);
    for (QWidget* w : QList<QWidget*>{host_,bind_,mqttPort_,udpPort_}) w->setEnabled(!field && !running_);
}
void MainWindow::setConfig(const AppConfig& c) {
    initialConfig_ = c; mode_->setCurrentIndex(c.mode=="field"?0:1); applyMode(); host_->setText(c.mqttHost); bind_->setText(c.udpBind); mqttPort_->setValue(c.mqttPort); udpPort_->setValue(c.udpPort);
    robot_->setCurrentIndex(robot_->findData(c.robotId));
}
AppConfig MainWindow::config() const {
    auto c=initialConfig_; c.mode=mode_->currentData().toString(); c.mqttHost=host_->text().trimmed(); c.udpBind=bind_->text().trimmed(); c.mqttPort=mqttPort_->value(); c.udpPort=udpPort_->value(); c.robotId=robot_->currentData().toInt(); return c;
}
void MainWindow::setRunning(bool running) {
    running_=running; mode_->setEnabled(!running); robot_->setEnabled(!running); connect_->setEnabled(!running); disconnect_->setEnabled(running);
    const bool editable=!running && mode_->currentData().toString()!="field";
    for(QWidget* w:QList<QWidget*>{host_,bind_,mqttPort_,udpPort_}) w->setEnabled(editable);
}
void MainWindow::setMqttStatus(bool ready,const QString& text) {
    mqttStatus_->setText(text); mqttStatus_->setProperty("online",ready); mqttStatus_->setStyleSheet(ready?"color:#6ee7b7;":"color:#ffcb71;");
    for(QWidget* w:QList<QWidget*>{sendCommon_,sendPerformance_,sendCustom_,input_}) w->setEnabled(ready);
    if (!ready) setInputEnabled(false);
}
void MainWindow::setInputEnabled(bool enabled) { const QSignalBlocker block(input_); input_->setChecked(enabled); }
void MainWindow::appendLog(const QString& text) { feedback_->setText(text); log_->appendPlainText(QDateTime::currentDateTime().toString("HH:mm:ss ")+text); }
void MainWindow::refreshState(const StateStore& store,qint64 now) {
    auto value=[&](const QString& topic,const QString& name)->QString {
        const auto fields=store.fields(topic);
        if (!fields.contains(name)) return QStringLiteral("未接入");
        if (!store.fresh(topic,now)) return QStringLiteral("已过期");
        return fields.value(name).toString();
    };
    const auto game=store.fields(topics::Game);
    if(store.fresh(topics::Game,now) && game.contains("current_stage")) {
        const QStringList stages{QStringLiteral("未开始"),QStringLiteral("准备阶段"),QStringLiteral("系统自检"),QStringLiteral("五秒倒计时"),QStringLiteral("比赛中"),QStringLiteral("比赛结算")};
        const int index=game.value("current_stage").toInt(); values_["stage"]->setText(index>=0&&index<stages.size()?stages[index]:QStringLiteral("未知阶段"));
    } else values_["stage"]->setText(value(topics::Game,"current_stage"));
    const auto time=value(topics::Game,"stage_countdown_sec"); bool ok=false; const int sec=time.toInt(&ok);
    values_["time"]->setText(ok?QStringLiteral("%1:%2").arg(qMax(0,sec)/60,2,10,QChar('0')).arg(qMax(0,sec)%60,2,10,QChar('0')):time);
    values_["pause"]->setText(store.fresh(topics::Game,now)&&game.contains("is_paused")?(game.value("is_paused").toBool()?QStringLiteral("已暂停"):QStringLiteral("未暂停")):value(topics::Game,"is_paused"));
    values_["id"]->setText(value(topics::Static,"robot_id"));
    auto ratio=[&](const QString& current,const QString& maximum) { const auto a=value(topics::Dynamic,current),b=value(topics::Static,maximum); return a+" / "+b; };
    values_["health"]->setText(ratio("current_health","max_health")); values_["heat"]->setText(ratio("current_heat","max_heat"));
    values_["ammo"]->setText(value(topics::Dynamic,"remaining_ammo")); values_["economy"]->setText(value(topics::Logistics,"remaining_economy"));
    values_["performance"]->setText(QStringLiteral("发射 %1 / 底盘 %2").arg(value(topics::PerformanceSync,"shooter"),value(topics::PerformanceSync,"chassis")));
    const auto respawn=store.fields(topics::Respawn);
    if(store.fresh(topics::Respawn,now)&&respawn.contains("is_pending_respawn")) values_["respawn"]->setText(respawn.value("is_pending_respawn").toBool()?QStringLiteral("等待复活 %1/%2").arg(value(topics::Respawn,"current_respawn_progress"),value(topics::Respawn,"total_respawn_progress")):QStringLiteral("未处于待复活状态"));
    else values_["respawn"]->setText(value(topics::Respawn,"is_pending_respawn"));
}
void MainWindow::setVideo(const QImage& image,bool stale,const QString& text,quint64 decoded,quint64 dropped,quint64 packets) {
    video_->setFrame(image,stale); video_->setMessage(text); videoStatus_->setText(text);
    metrics_->setText(QStringLiteral("已解码 %1 帧  ·  收包 %2  ·  丢弃 %3").arg(decoded).arg(packets).arg(dropped));
}
}

