#pragma once
#include <QStringList>
namespace rm::topics {
inline const QString Game = QStringLiteral("GameStatus");
inline const QString Static = QStringLiteral("RobotStaticStatus");
inline const QString Dynamic = QStringLiteral("RobotDynamicStatus");
inline const QString Logistics = QStringLiteral("GlobalLogisticsStatus");
inline const QString Respawn = QStringLiteral("RobotRespawnStatus");
inline const QString PerformanceSync = QStringLiteral("RobotPerformanceSelectionSync");
inline const QString CustomUp = QStringLiteral("CustomByteBlock");
inline const QString Common = QStringLiteral("CommonCommand");
inline const QString Performance = QStringLiteral("RobotPerformanceSelectionCommand");
inline const QString Keyboard = QStringLiteral("KeyboardMouseControl");
inline const QString CustomDown = QStringLiteral("CustomControl");
inline const QString Modules = QStringLiteral("RobotModuleStatus");
inline const QString Penalty = QStringLiteral("PenaltyInfo");
inline const QString Global = QStringLiteral("GlobalUnitStatus");
inline QStringList subscriptions() { return {Game, Static, Dynamic, Logistics, Respawn, PerformanceSync, CustomUp, Modules, Penalty, Global}; }
}

