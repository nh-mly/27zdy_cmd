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
#include <QScrollArea>
#include <QResizeEvent>
namespace rm {
MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("RM 自定义终端 · 2027 基础版")); resize(1280,860);
    auto* central = new QWidget(this); setCentralWidget(central); auto* root = new QVBoxLayout(central); root->setContentsMargins(20,16,20,16); root->setSpacing(12);
    auto* header = new QHBoxLayout; auto* title = new QLabel(QStringLiteral("RM  /  自定义终端")); title->setObjectName("title"); header->addWidget(title);
    auto* edition = new QLabel(QStringLiteral("2027 基础版  ·  C++ / Qt")); edition->setObjectName("muted"); header->addWidget(edition); header->addStretch();
    mqttStatus_ = new QLabel(QStringLiteral("MQTT 未连接")); mqttStatus_->setObjectName("badge"); header->addWidget(mqttStatus_); root->addLayout(header);

    connectionGroup_ = new QGroupBox(QStringLiteral("连接配置")); auto* settings = new QGridLayout(connectionGroup_);
    competition_ = new QComboBox;
    competition_->addItem(QStringLiteral("联盟赛 3V3"),"rmul3v3"); competition_->addItem(QStringLiteral("联盟赛步兵对抗"),"rmul1v1"); competition_->addItem(QStringLiteral("系列赛通用（需另核规则）"),"series");
    penaltyHandling_ = new QComboBox;
    penaltyHandling_->addItem(QStringLiteral("终端执行判罚遮挡"),"local"); penaltyHandling_->addItem(QStringLiteral("官方上游已遮挡（需验证）"),"upstream");
    penaltyHandling_->setToolTip(QStringLiteral("默认本地遮挡；仅确认官方已完整执行操作界面遮挡后，才能使用上游模式。判罚事件时长与计数仍须实机核对。"));
    settings->addWidget(new QLabel(QStringLiteral("赛事规则")),0,0); settings->addWidget(competition_,0,1,1,2);
    settings->addWidget(new QLabel(QStringLiteral("判罚显示")),0,3); settings->addWidget(penaltyHandling_,0,4,1,4);
    mode_ = new QComboBox; mode_->addItem(QStringLiteral("现场模式"),"field"); mode_->addItem(QStringLiteral("本地联调"),"local");
    host_ = new QLineEdit; bind_ = new QLineEdit; mqttPort_ = new QSpinBox; udpPort_ = new QSpinBox; mqttPort_->setRange(1,65535); udpPort_->setRange(1,65535);
    robot_ = new QComboBox;
    for (int side : {0,100}) for (int id : {1,3,4,5,6,7,8,9}) robot_->addItem(QStringLiteral("%1 %2 号").arg(side ? QStringLiteral("蓝方") : QStringLiteral("红方")).arg(id),side+id);
    const QStringList labels{QStringLiteral("运行模式"),QStringLiteral("MQTT 服务器"),QStringLiteral("MQTT 端口"),QStringLiteral("UDP 本机地址"),QStringLiteral("UDP 端口"),QStringLiteral("机器人身份")};
    QList<QWidget*> controls{mode_,host_,mqttPort_,bind_,udpPort_,robot_};
    for (int i=0;i<controls.size();++i) { settings->addWidget(new QLabel(labels[i]),1,i); settings->addWidget(controls[i],2,i); }
    connect_ = new QPushButton(QStringLiteral("连接")); connect_->setObjectName("primary"); disconnect_ = new QPushButton(QStringLiteral("断开")); disconnect_->setEnabled(false);
    settings->addWidget(connect_,2,6); settings->addWidget(disconnect_,2,7); root->addWidget(connectionGroup_);
    ruleStatus_ = new QLabel(QStringLiteral("等待比赛状态；发送成功不等于业务执行成功")); ruleStatus_->setWordWrap(true); ruleStatus_->setObjectName("muted"); root->addWidget(ruleStatus_);
    connect(competition_,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{applyCompetition();});
    connect(robot_,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{applyCompetition();});
    connect(mode_,qOverload<int>(&QComboBox::currentIndexChanged),this,[this]{applyMode();});
    connect(connect_,&QPushButton::clicked,this,&MainWindow::connectRequested); connect(disconnect_,&QPushButton::clicked,this,&MainWindow::disconnectRequested);

    auto* main = new QHBoxLayout; main->setSpacing(12); auto* videoColumn = new QVBoxLayout;
    videoStatus_ = new QLabel(QStringLiteral("图传未启动")); videoColumn->addWidget(videoStatus_); video_ = new VideoWidget; videoColumn->addWidget(video_,1);
    metrics_ = new QLabel(QStringLiteral("已解码 0 帧  ·  收包 0  ·  丢弃 0")); metrics_->setObjectName("muted"); videoColumn->addWidget(metrics_); main->addLayout(videoColumn,1);
    auto* status = new QGroupBox(QStringLiteral("比赛与机器人状态")); auto* statusLayout = new QFormLayout(status);
    const QList<QPair<QString,QString>> fields{{"stage",QStringLiteral("比赛阶段")},{"time",QStringLiteral("剩余时间")},{"pause",QStringLiteral("暂停状态")},{"id",QStringLiteral("机器人 ID")},{"health",QStringLiteral("当前血量")},{"heat",QStringLiteral("当前热量")},{"ammo",QStringLiteral("允许发弹量")},{"economy",QStringLiteral("己方经济")},{"performance",QStringLiteral("性能体系")},{"respawn",QStringLiteral("复活状态")}};
    for (const auto& pair:fields) { auto* l = new QLabel(QStringLiteral("未接入")); l->setWordWrap(true); l->setObjectName("value"); values_.insert(pair.first,l); statusLayout->addRow(pair.second,l); }
    const QList<QPair<QString,QString>> extra{{"connection",QStringLiteral("机器人连接")},{"alive",QStringLiteral("存活状态")},{"buffer",QStringLiteral("缓冲能量")},{"power",QStringLiteral("功率上限")},{"cooling",QStringLiteral("冷却速率")},{"modules",QStringLiteral("模块状态")},{"modular",QStringLiteral("42mm 安装权限")},{"cp",QStringLiteral("双方控制度")},{"penalty",QStringLiteral("判罚状态")}};
    for(const auto& pair:extra){auto* l=new QLabel(QStringLiteral("未接入"));l->setWordWrap(true);values_.insert(pair.first,l);statusLayout->addRow(pair.second,l);}
    auto* scroll=new QScrollArea;scroll->setWidgetResizable(true);scroll->setWidget(status);scroll->setFixedWidth(330);main->addWidget(scroll);root->addLayout(main,1);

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
    connect(command_,qOverload<int>(&QComboBox::currentIndexChanged),this,[this] { const int type = command_->currentData().toInt(); amount_->setValue(type<=2?10:0); setOperationAccess(access_); });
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
    penaltyOverlay_=new QLabel(central);penaltyOverlay_->setAlignment(Qt::AlignCenter);penaltyOverlay_->setWordWrap(true);penaltyOverlay_->setStyleSheet("background:#05080c;color:#ffcb71;font-size:26px;padding:40px;");penaltyOverlay_->hide();
    applyCompetition();
    setMqttStatus(false,QStringLiteral("MQTT 未连接"));
}
void MainWindow::applyCompetition() {
    const auto oldId=robot_->currentData().toInt(); const auto oldCmd=command_->currentData().toInt();
    const QSignalBlocker robotBlock(robot_), commandBlock(command_);
    robot_->clear(); const auto event=competition_->currentData().toString();
    const QList<int> ids=event=="rmul1v1"?QList<int>{3}:(event=="rmul3v3"?QList<int>{1,3,7}:QList<int>{1,3,4,5,6,7,8,9});
    for(int side:{0,100}) for(int id:ids) robot_->addItem(QStringLiteral("%1 %2 号").arg(side?QStringLiteral("蓝方"):QStringLiteral("红方")).arg(id),side+id);
    auto index=robot_->findData(oldId);robot_->setCurrentIndex(index>=0?index:robot_->findData(3));
    command_->clear();
    if(event=="series") {
        const QStringList names{QStringLiteral("兑换 17mm 发弹量"),QStringLiteral("兑换 42mm 发弹量"),QStringLiteral("确认复活"),QStringLiteral("兑换立即复活"),QStringLiteral("远程兑换发弹量"),QStringLiteral("远程兑换血量")};
        for(int i=0;i<names.size();++i)command_->addItem(names[i],i+1);
    }else if(event=="rmul3v3") {
        const int base=robot_->currentData().toInt()%100;
        if(base==1)command_->addItem(QStringLiteral("兑换 42mm 发弹量"),2);
        else if(base==3)command_->addItem(QStringLiteral("兑换 17mm 发弹量"),1);
        else command_->addItem(QStringLiteral("哨兵局内不可增加发弹量"),0);
    }
    else command_->addItem(QStringLiteral("本赛事无兑换/复活操作"),0);
    index=command_->findData(oldCmd);if(index>=0)command_->setCurrentIndex(index);
}
void MainWindow::resizeEvent(QResizeEvent* event){QMainWindow::resizeEvent(event);if(penaltyOverlay_)penaltyOverlay_->setGeometry(centralWidget()->rect());}
void MainWindow::applyMode() {
    const bool field = mode_->currentData().toString()=="field";
    host_->setText(field?"192.168.12.1":"127.0.0.1"); bind_->setText(field?"192.168.12.2":"127.0.0.1"); mqttPort_->setValue(3333); udpPort_->setValue(3334);
    for (QWidget* w : QList<QWidget*>{host_,bind_,mqttPort_,udpPort_}) w->setEnabled(!field && !running_);
}
void MainWindow::setConfig(const AppConfig& c) {
    initialConfig_ = c; competition_->setCurrentIndex(competition_->findData(c.competition)); penaltyHandling_->setCurrentIndex(penaltyHandling_->findData(c.penaltyHandling));applyCompetition();mode_->setCurrentIndex(c.mode=="field"?0:1); applyMode(); host_->setText(c.mqttHost); bind_->setText(c.udpBind); mqttPort_->setValue(c.mqttPort); udpPort_->setValue(c.udpPort);
    robot_->setCurrentIndex(robot_->findData(c.robotId));
}
AppConfig MainWindow::config() const {
    auto c=initialConfig_; c.competition=competition_->currentData().toString();c.penaltyHandling=penaltyHandling_->currentData().toString();c.mode=mode_->currentData().toString(); c.mqttHost=host_->text().trimmed(); c.udpBind=bind_->text().trimmed(); c.mqttPort=mqttPort_->value(); c.udpPort=udpPort_->value(); c.robotId=robot_->currentData().toInt(); return c;
}
void MainWindow::setRunning(bool running) {
    running_=running; mode_->setEnabled(!running); robot_->setEnabled(!running); connect_->setEnabled(!running); disconnect_->setEnabled(running);
    competition_->setEnabled(!running);penaltyHandling_->setEnabled(!running);
    const bool editable=!running && mode_->currentData().toString()!="field";
    for(QWidget* w:QList<QWidget*>{host_,bind_,mqttPort_,udpPort_}) w->setEnabled(editable);
}
void MainWindow::setMqttStatus(bool ready,const QString& text) {
    mqttStatus_->setText(text); mqttStatus_->setProperty("online",ready); mqttStatus_->setStyleSheet(ready?"color:#6ee7b7;":"color:#ffcb71;");
    mqttReady_=ready;setOperationAccess(access_);
    if (!ready) setInputEnabled(false);
}
void MainWindow::setOperationAccess(const OperationAccess& a) {
    access_=a;const bool control=mqttReady_&&a.control;const int type=command_->currentData().toInt();
    const bool common=mqttReady_&&((type==1&&a.exchange17)||(type==2&&a.exchange42)||(type>=3&&a.genericCommands&&a.control));
    sendCommon_->setEnabled(common);amount_->setEnabled(common&&type<=2);
    sendPerformance_->setEnabled(mqttReady_&&a.performance);shooter_->setEnabled(mqttReady_&&a.performance);chassis_->setEnabled(mqttReady_&&a.performance);
    sendPerformance_->setToolTip(a.performanceReason);sendCustom_->setEnabled(control);input_->setEnabled(control);input_->setToolTip(a.controlReason);
    const auto reason=mqttReady_?a.controlReason:QStringLiteral("等待 MQTT 连接及机器人状态");
    ruleStatus_->setText((control?QStringLiteral("控制条件就绪"):QStringLiteral("控制不可用：%1").arg(reason))+QStringLiteral("  ·  兑换仍需激活己方补给区，由官方系统判断"));
    values_["penalty"]->setText(a.penaltyText);
    penaltyOverlay_->setGeometry(centralWidget()->rect());penaltyOverlay_->setText(a.maskText+QStringLiteral("\n操作界面按判罚遮挡\n具体时长以官方链路为准"));
    penaltyOverlay_->setVisible(a.localMask&&running_);if(a.localMask)penaltyOverlay_->raise();
}
void MainWindow::setInputEnabled(bool enabled) { const QSignalBlocker block(input_); input_->setChecked(enabled); }
void MainWindow::appendLog(const QString& text) { feedback_->setText(text); log_->appendPlainText(QDateTime::currentDateTime().toString("HH:mm:ss ")+text); }
void MainWindow::refreshState(const StateStore& store,qint64 now) {
    auto value=[&](const QString& topic,const QString& name)->QString {
        const auto fields=store.fields(topic);
        if (!fields.contains(name)) return QStringLiteral("未接入");
        if (!store.fresh(topic,now)) return QStringLiteral("已过期");
        const auto v=fields.value(name);
        if(v.metaType().id()==QMetaType::Float||v.metaType().id()==QMetaType::Double)return QString::number(v.toDouble(),'f',1);
        return v.toString();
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
    const auto stat=store.fields(topics::Static);
    auto enumValue=[&](const QString& name,const QStringList& names){if(!store.fresh(topics::Static,now)||!stat.contains(name))return value(topics::Static,name);return names.value(stat.value(name).toInt(),QStringLiteral("未知"));};
    values_["connection"]->setText(enumValue("connection_state",{QStringLiteral("离线"),QStringLiteral("在线")}));
    values_["alive"]->setText(enumValue("alive_state",{QStringLiteral("未知"),QStringLiteral("存活"),QStringLiteral("战亡")}));
    values_["buffer"]->setText(value(topics::Dynamic,"current_buffer_energy")+" J");values_["power"]->setText(value(topics::Static,"max_power")+" W");values_["cooling"]->setText(value(topics::Static,"heat_cooldown_rate")+" /s");
    if(store.fresh(topics::Modules,now)){
        const auto m=store.fields(topics::Modules);QStringList summaries;
        const QList<QPair<QString,QString>> parts{{"main_controller",QStringLiteral("主控")},{"power_manager",QStringLiteral("电源")},{"armor",QStringLiteral("装甲")},{"rfid",QStringLiteral("RFID")},{"capacitor",QStringLiteral("电容")},{"video_transmission",QStringLiteral("图传")},{"small_shooter",QStringLiteral("17mm")},{"big_shooter",QStringLiteral("42mm")}};
        for(const auto& p:parts)summaries<<p.second+":"+(m.contains(p.first)?QStringList{QStringLiteral("离线"),QStringLiteral("在线"),QStringLiteral("安装异常")}.value(m.value(p.first).toInt(),QStringLiteral("未知")):QStringLiteral("未接入"));
        values_["modules"]->setText(summaries.join("  "));values_["modular"]->setText(m.contains("modular_42mm")?(m.value("modular_42mm").toUInt()?QStringLiteral("允许安装（非安装完成）"):QStringLiteral("无安装权限")):QStringLiteral("未接入"));
    }else{values_["modules"]->setText(value(topics::Modules,"main_controller"));values_["modular"]->setText(value(topics::Modules,"modular_42mm"));}
    values_["cp"]->setText(value(topics::Global,"total_CP_ally")+" / "+value(topics::Global,"total_CP_enemy"));
    values_["cp"]->setToolTip(QStringLiteral("己方 / 对方；直接显示官方 total_CP 字段，赛事对应含义需在实机联调中核对。"));
    auto selection=[&](const QString& name,const QStringList& names){const auto text=value(topics::PerformanceSync,name);bool valid=false;const int n=text.toInt(&valid);return valid?names.value(n,QStringLiteral("未知")):text;};
    values_["performance"]->setText(QStringLiteral("%1 / %2").arg(selection("shooter",{QStringLiteral("不适用"),QStringLiteral("冷却优先"),QStringLiteral("爆发优先")}),selection("chassis",{QStringLiteral("不适用"),QStringLiteral("血量优先"),QStringLiteral("功率优先")})));
    const auto respawn=store.fields(topics::Respawn);
    if(store.fresh(topics::Respawn,now)&&respawn.contains("is_pending_respawn")) values_["respawn"]->setText(respawn.value("is_pending_respawn").toBool()?QStringLiteral("等待复活 %1/%2").arg(value(topics::Respawn,"current_respawn_progress"),value(topics::Respawn,"total_respawn_progress")):QStringLiteral("未处于待复活状态"));
    else values_["respawn"]->setText(value(topics::Respawn,"is_pending_respawn"));
}
void MainWindow::setVideo(const QImage& image,bool stale,const QString& text,quint64 decoded,quint64 dropped,quint64 packets) {
    video_->setFrame(image,stale); video_->setMessage(text); videoStatus_->setText(text);
    metrics_->setText(QStringLiteral("已解码 %1 帧  ·  收包 %2  ·  丢弃 %3").arg(decoded).arg(packets).arg(dropped));
}
}

