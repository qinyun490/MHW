# UE5 第三人称狩猎战斗 Demo

基于 Unreal Engine 5.7 和 C++ 的 Gameplay 项目。此仓库用于展示运行时代码、配置和测试。

| 实现 | 代码入口 |
| --- | --- |
| 玩家输入、移动与数据驱动招式 | [Hunter](Source/MHW/Private/Hunter) |
| 盾斧防御与追加伤害、弓箭弹道与伤口集中攻击 | [Weapons](Source/MHW/Private/Hunter/Weapons) |
| 动画驱动扫掠、命中确认、GAS 属性与状态结算 | [Combat](Source/MHW/Private/Combat) |
| 怪物行为树、部位破坏与形态切换 | [AI](Source/MHW/Private/AI)、[怪物执行入口](Source/MHW/Private/Em160.cpp) |
| 战斗界面、伤害反馈与结算 | [UI](Source/MHW/Private/UI) |
| 自动化测试与布料工具 | [Tests](Source/MHW/Private/Tests)、[布料插件](Plugins/HunterClothTools) |

## 战斗逻辑示例

- [受击位移](Source/MHW/Private/Hunter/HunterMovementComponent.cpp) 根据蒙太奇进度计算每帧翻滚位移，遇到阻挡时停止，避免起身后补走剩余距离。
- [弓箭集中攻击](Source/MHW/Private/Hunter/Weapons/BowFocusShot.cpp) 分别限制伤口和插箭的锁定数量，防止插箭占满伤口名额。
- [战斗结束](Source/MHW/Private/Hunter/HunterGameMode.cpp) 清理目标怪物留下的延时爆炸区域，避免结算后继续造成伤害。

## 运行范围

仓库为源码展示版。完整演示依赖本地原工程的关卡、蓝图、数据表和动画等 UE 资产。直接克隆后可阅读源码。恢复对应资产后，使用 UE 5.7 和 Visual Studio 2022 构建 MHWEditor 并打开项目。

恢复资产后可在编辑器控制台执行 `Automation RunTests MHW.`，运行猎人战斗与怪物状态的自动化测试。
