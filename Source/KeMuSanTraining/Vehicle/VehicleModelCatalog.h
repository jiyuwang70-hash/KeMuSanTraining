// 国内驾校主流及拓展科目三考试车型档案数据表（纯头文件，零魔法数字）
// 涵盖 C1/C2（一汽-大众/东风悦达起亚/东风雪铁龙爱丽舍）、B2 三轴重卡、A1 大型客车、军照猛士与 6×6 战术卡车
#pragma once

#include "CoreMinimal.h"
#include "ExamTypes.h"

struct FVehicleModelProfile
{
	EExamVehicleModel Model = EExamVehicleModel::VW_Jetta;
	ELicenseClass LicenseClass = ELicenseClass::C1_C2;
	EVehicleBodyGroup BodyGroup = EVehicleBodyGroup::Sedan;
	ELightControlScheme LightScheme = ELightControlScheme::GermanKnobAndStalk;

	const TCHAR* DisplayName = TEXT("");
	const TCHAR* ShortTag = TEXT("");
	const TCHAR* LicenseBadge = TEXT("C1/C2");
	const TCHAR* RoofSignText = TEXT("");

	// 外壳视觉比例（仅轿车组使用；大客/重卡/军车各自使用专用网格）
	FVector BodyVisualScale = FVector::OneVector;
	FLinearColor DefaultPaintColor = FLinearColor(0.82f, 0.85f, 0.90f);
	bool bMatteMilitaryPaint = false;
	bool bShowHoodInCockpit = true;

	// 车顶标牌、方向盘与大型车第一人称专属仪表台托板
	FVector RoofSignLoc = FVector(-18.f, 0.f, 146.5f);
	FVector SteeringWheelLoc = FVector(24.f, -38.f, 97.f);
	float SteeringWheelPitchDeg = -35.f;
	float SteeringWheelScale = 1.0f;
	bool bShowHeavyDashBoard = false;
	FVector HeavyDashLoc = FVector(45.f, 0.f, 88.f);
	FVector HeavyDashScale = FVector(0.45f, 1.85f, 0.24f);

	// 第一人称主驾座舱眼睛视点、俯仰与广角视野
	FVector CockpitCamLoc = FVector(-20.f, -35.f, 117.f);
	float CockpitCamPitch = -7.5f;
	float CockpitCamFov = 98.f;

	// 左右 A 柱几何参数
	float PillarBaseX = 100.f;
	float PillarTopX = 58.f;
	float PillarBaseY = 79.f;
	float PillarTopY = 69.f;
	float PillarBaseZ = 90.f;
	float PillarTopZ = 136.f;
	float PillarThicknessCm = 4.6f;
	FLinearColor PillarTrimColor = FLinearColor(0.11f, 0.12f, 0.14f);

	// 车型专属前机盖视觉特征（平头重卡/大客车 bShowHoodInCockpit=false）
	float HoodBackX = 96.f;
	float HoodFrontX = 214.f;
	float HoodHeightZ = 85.5f;
	float HoodSlopePitch = -4.2f;
	float HoodHalfWidthY = 78.f;

	// 左/右车外 3D 实体后视镜与车内中央实体后视镜坐标
	FVector OuterMirrorLocL = FVector(46.f, -104.f, 102.5f);
	FVector OuterMirrorLocR = FVector(74.f, 92.f, 101.5f);
	FVector OuterMirrorSizeCm = FVector(8.5f, 19.5f, 12.2f);
	FVector InteriorMirrorLoc = FVector(40.f, 2.f, 125.0f);

	// 追尾镜头与三面 SceneCapture2D 捕获点位
	float ChaseArmLengthCm = 680.f;
	FVector ChaseArmOffset = FVector(-40.f, 0.f, 120.f);
	float ChaseArmPitchDeg = -11.f;
	FVector MirrorCaptureLocL = FVector(64.f, -108.f, 96.f);
	FVector MirrorCaptureLocR = FVector(64.f, 108.f, 96.f);
	FVector MirrorCaptureLocI = FVector(-210.f, 0.0f, 134.f);

	// 前照灯聚光与尾灯地面红光坐标
	FVector HeadlightLocL = FVector(215.f, -68.f, 66.f);
	FVector HeadlightLocR = FVector(215.f, 68.f, 66.f);
	FVector TaillightGlowLoc = FVector(-242.f, 0.f, 54.f);

	// 动力学与底盘参数（保持 RideHeightCm=85.f 恒定，确保任意车型来回切换零跳车穿地）
	FVector RootBoxExtent = FVector(215.f, 98.f, 55.f);
	FVector RoofHullExtent = FVector(115.f, 85.f, 55.f);
	FVector RoofHullRelLoc = FVector(-20.f, 0.f, 50.f);
	float MassKg = 1400.f;
	int32 AxleCount = 2;
	float AxleX[3] = { 134.f, -124.f, 0.f };
	float HalfTrackCm = 81.f;
	float WheelRadiusCm = 32.5f;
	float WheelMeshScale = 1.0f;
	float WheelbaseM = 2.70f;
	uint8 DriveMode = 0; // 0=FWD, 1=RWD, 2=AWD
	float BaseTireFriction = 1.20f;
	float AntiRollFactor = 0.22f;

	// 动力总成与制动配置
	bool bDieselTorqueCurve = false;
	float MaxTorqueNm = 155.f;
	float IdleRpm = 850.f;
	float MaxRpm = 6200.f;
	float RedlineRpm = 5200.f;
	float FinalDriveRatio = 4.10f;
	float FrontalAreaM2 = 2.15f;
	float AeroDragCoeff = 0.31f;
	float MaxBrakeTorqueNm = 4200.f;
	float HandbrakeTorqueNm = 2600.f;
	bool bAirBrake = false;
	bool bHeavyDieselAudio = false;
	bool bMilitaryBlackoutCapable = false;

	// 车距与驾校看点真值参数
	float EffectiveHalfWidthM = 0.98f;
	float StopLineRefDistM = 4.60f;
	float SightPullOverDistM = 12.0f;
	float SightLaneCenterDistM = 14.0f;
	float SightLeftWheelDistM = 10.0f;

	// 看点与灯光机构全中文指引
	const TCHAR* SightTip_PullOver = TEXT("");
	const TCHAR* SightTip_General = TEXT("");
	const TCHAR* LightSchemeTitle = TEXT("");
	const TCHAR* MainSwitchGuide = TEXT("");
	const TCHAR* FlashBeamGuide = TEXT("");
	const TCHAR* LightExamOptionTexts[5] = {};
};

inline const FVehicleModelProfile& GetVehicleModelProfile(EExamVehicleModel Model)
{
	static const FVehicleModelProfile VW = []()
	{
		FVehicleModelProfile P;
		P.Model = EExamVehicleModel::VW_Jetta;
		P.LicenseClass = ELicenseClass::C1_C2;
		P.BodyGroup = EVehicleBodyGroup::Sedan;
		P.LightScheme = ELightControlScheme::GermanKnobAndStalk;
		P.DisplayName = TEXT("一汽-大众 捷达/宝来");
		P.ShortTag = TEXT("大众·旋钮");
		P.LicenseBadge = TEXT("C1/C2");
		P.RoofSignText = TEXT("大众教练");
		P.BodyVisualScale = FVector(1.00f, 1.00f, 1.00f);

		P.CockpitCamLoc = FVector(-20.f, -35.f, 117.f);
		P.CockpitCamPitch = -7.5f;
		P.CockpitCamFov = 98.f;

		P.PillarBaseX = 100.f;
		P.PillarTopX = 58.f;
		P.PillarBaseY = 79.f;
		P.PillarTopY = 69.f;
		P.PillarBaseZ = 90.f;
		P.PillarTopZ = 136.f;
		P.PillarThicknessCm = 4.6f;
		P.PillarTrimColor = FLinearColor(0.11f, 0.12f, 0.14f);

		P.HoodFrontX = 214.f;
		P.HoodHeightZ = 85.5f;
		P.HoodSlopePitch = -4.2f;
		P.HoodHalfWidthY = 78.f;

		P.OuterMirrorLocL = FVector(46.f, -104.f, 102.5f);
		P.OuterMirrorLocR = FVector(74.f, 92.f, 101.5f);
		P.OuterMirrorSizeCm = FVector(8.5f, 19.5f, 12.2f);
		P.InteriorMirrorLoc = FVector(40.f, 2.f, 125.0f);

		P.EffectiveHalfWidthM = 0.98f;
		P.StopLineRefDistM = 4.60f;
		P.SightPullOverDistM = 12.0f;
		P.SightLaneCenterDistM = 14.0f;
		P.SightLeftWheelDistM = 10.0f;

		P.SightTip_PullOver = TEXT("一汽-大众长机盖(齐线留4.6m)：红点缓慢压住右白实线，右镜查车距30cm内回正刹停。");
		P.SightTip_General = TEXT("大众稳重坐姿：宽直机盖双筋居中，绿点压右白线，左下旋钮控大灯/拨杆前推远光。");
		P.LightSchemeTitle = TEXT("德系：仪表台独立旋钮 + 左拨杆");
		P.MainSwitchGuide = TEXT("仪表台左下圆形旋钮：右拧1格示廓，右拧2格近光，向外拔1格开雾灯");
		P.FlashBeamGuide = TEXT("左拨杆前推=远光常亮；向怀里连抬2下=播闪光灯（远近交替）");
		P.LightExamOptionTexts[0] = TEXT("[1] 近光灯：左下旋钮右拧2格至近光");
		P.LightExamOptionTexts[1] = TEXT("[2] 远光灯：旋钮在近光位 + 左拨杆向前推");
		P.LightExamOptionTexts[2] = TEXT("[3] 远近交替：左拨杆向怀里连抬2下播闪光");
		P.LightExamOptionTexts[3] = TEXT("[4] 示廓+双闪：旋钮拧1格 + 中控三角双闪");
		P.LightExamOptionTexts[4] = TEXT("[5] 雾灯+双闪：旋钮向外拔出开雾灯 + 双闪");
		return P;
	}();

	static const FVehicleModelProfile Kia = []()
	{
		FVehicleModelProfile P;
		P.Model = EExamVehicleModel::Kia_Forte;
		P.LicenseClass = ELicenseClass::C1_C2;
		P.BodyGroup = EVehicleBodyGroup::Sedan;
		P.LightScheme = ELightControlScheme::KoreanIntegratedStalk;
		P.DisplayName = TEXT("东风悦达起亚 福瑞迪/K2");
		P.ShortTag = TEXT("起亚·拨杆");
		P.LicenseBadge = TEXT("C1/C2");
		P.RoofSignText = TEXT("起亚教练");
		P.BodyVisualScale = FVector(0.95f, 0.94f, 0.99f);

		P.CockpitCamLoc = FVector(-13.f, -33.f, 113.5f);
		P.CockpitCamPitch = -8.5f;
		P.CockpitCamFov = 100.f;

		P.PillarBaseX = 100.f;
		P.PillarTopX = 48.f;
		P.PillarBaseY = 78.f;
		P.PillarTopY = 68.f;
		P.PillarBaseZ = 89.f;
		P.PillarTopZ = 135.f;
		P.PillarThicknessCm = 3.8f;
		P.PillarTrimColor = FLinearColor(0.24f, 0.25f, 0.27f);

		P.HoodFrontX = 188.f;
		P.HoodHeightZ = 82.5f;
		P.HoodSlopePitch = -7.2f;
		P.HoodHalfWidthY = 74.f;

		P.OuterMirrorLocL = FVector(48.f, -98.f, 100.5f);
		P.OuterMirrorLocR = FVector(76.f, 88.f, 99.5f);
		P.OuterMirrorSizeCm = FVector(8.0f, 18.0f, 11.4f);
		P.InteriorMirrorLoc = FVector(42.f, 2.f, 123.5f);

		P.EffectiveHalfWidthM = 0.92f;
		P.StopLineRefDistM = 3.90f;
		P.SightPullOverDistM = 11.2f;
		P.SightLaneCenterDistM = 13.2f;
		P.SightLeftWheelDistM = 9.4f;

		P.SightTip_PullOver = TEXT("悦达起亚短前悬(齐线留3.9m)：机盖低短更贴线，车身窄6cm注意红点压右白线。");
		P.SightTip_General = TEXT("起亚低靠前视野：A柱更细倾角大，无仪表台旋钮，全部灯光在左拨杆双旋环上操作。");
		P.LightSchemeTitle = TEXT("韩系：无旋钮 · 左拨杆双旋环一体");
		P.MainSwitchGuide = TEXT("左拨杆外端旋环向前拧1格示廓、拧2格近光；内侧旋环转开雾灯");
		P.FlashBeamGuide = TEXT("左拨杆前推=远光常亮；向怀里连抬2下=播闪光灯（远近交替）");
		P.LightExamOptionTexts[0] = TEXT("[1] 近光灯：左拨杆外端旋环向前拧2格");
		P.LightExamOptionTexts[1] = TEXT("[2] 远光灯：旋环在近光位 + 拨杆向前推");
		P.LightExamOptionTexts[2] = TEXT("[3] 远近交替：左拨杆向怀里连抬2下播闪光");
		P.LightExamOptionTexts[3] = TEXT("[4] 示廓+双闪：外端旋环拧1格 + 三角双闪");
		P.LightExamOptionTexts[4] = TEXT("[5] 雾灯+双闪：拧内侧雾灯环 + 三角双闪");
		return P;
	}();

	static const FVehicleModelProfile Citroen = []()
	{
		FVehicleModelProfile P;
		P.Model = EExamVehicleModel::Citroen_Elysee;
		P.LicenseClass = ELicenseClass::C1_C2;
		P.BodyGroup = EVehicleBodyGroup::Sedan;
		P.LightScheme = ELightControlScheme::FrenchPullToggleStalk;
		P.DisplayName = TEXT("东风雪铁龙 爱丽舍");
		P.ShortTag = TEXT("爱丽舍·回拉");
		P.LicenseBadge = TEXT("C1/C2");
		P.RoofSignText = TEXT("法系教练");
		P.BodyVisualScale = FVector(0.97f, 0.96f, 1.03f);

		P.CockpitCamLoc = FVector(-18.f, -34.f, 120.5f);
		P.CockpitCamPitch = -9.2f;
		P.CockpitCamFov = 98.f;

		P.PillarBaseX = 95.f;
		P.PillarTopX = 54.f;
		P.PillarBaseY = 79.f;
		P.PillarTopY = 69.f;
		P.PillarBaseZ = 91.f;
		P.PillarTopZ = 138.f;
		P.PillarThicknessCm = 4.2f;
		P.PillarTrimColor = FLinearColor(0.30f, 0.29f, 0.27f);

		P.HoodFrontX = 196.f;
		P.HoodHeightZ = 84.5f;
		P.HoodSlopePitch = -5.8f;
		P.HoodHalfWidthY = 75.f;

		P.OuterMirrorLocL = FVector(46.f, -100.f, 103.5f);
		P.OuterMirrorLocR = FVector(74.f, 90.f, 102.5f);
		P.OuterMirrorSizeCm = FVector(8.2f, 18.5f, 11.8f);
		P.InteriorMirrorLoc = FVector(40.f, 2.f, 127.0f);

		P.EffectiveHalfWidthM = 0.94f;
		P.StopLineRefDistM = 3.70f;
		P.SightPullOverDistM = 10.8f;
		P.SightLaneCenterDistM = 12.8f;
		P.SightLeftWheelDistM = 9.2f;

		P.SightTip_PullOver = TEXT("爱丽舍高坐姿短车头(齐线留3.7m)：前视盲区更短，红点压白线右镜微修至30cm内。");
		P.SightTip_General = TEXT("法系特色拨杆：不可前推！轻拉闪灯，重拉越过卡点切换远近光常亮。");
		P.LightSchemeTitle = TEXT("法系：双旋环 · 远近均向怀里拉");
		P.MainSwitchGuide = TEXT("左拨杆外端旋环拧1格示廓、拧2格近光；内侧环向上旋开雾灯");
		P.FlashBeamGuide = TEXT("不可前推！轻拉2下=播闪光灯；重拉过档=远/近光切换");
		P.LightExamOptionTexts[0] = TEXT("[1] 近光灯：左拨杆外端旋环拧2格");
		P.LightExamOptionTexts[1] = TEXT("[2] 远光灯：拨杆向怀里重拉过档(不可前推)");
		P.LightExamOptionTexts[2] = TEXT("[3] 远近交替：向怀里轻拉2下播闪光");
		P.LightExamOptionTexts[3] = TEXT("[4] 示廓+双闪：外端旋环拧1格 + 三角双闪");
		P.LightExamOptionTexts[4] = TEXT("[5] 雾灯+双闪：向上旋内侧雾灯环 + 双闪");
		return P;
	}();

	static const FVehicleModelProfile HeavyTruck = []()
	{
		FVehicleModelProfile P;
		P.Model = EExamVehicleModel::B2_HeavyTruck;
		P.LicenseClass = ELicenseClass::B2_Truck;
		P.BodyGroup = EVehicleBodyGroup::HeavyTruck;
		P.LightScheme = ELightControlScheme::CommercialRockerAndStalk;
		P.DisplayName = TEXT("解放/重汽 三轴重型货车");
		P.ShortTag = TEXT("B2重卡·气刹");
		P.LicenseBadge = TEXT("B2大货");
		P.RoofSignText = TEXT("B2教练");
		P.DefaultPaintColor = FLinearColor(0.10f, 0.30f, 0.62f);
		P.bShowHoodInCockpit = false;

		P.RoofSignLoc = FVector(325.f, 0.f, 336.f);
		P.SteeringWheelLoc = FVector(389.f, -62.f, 204.f);
		P.SteeringWheelPitchDeg = -52.f;
		P.SteeringWheelScale = 1.28f;
		P.bShowHeavyDashBoard = true;
		P.HeavyDashLoc = FVector(415.f, 0.f, 186.f);
		P.HeavyDashScale = FVector(0.55f, 2.26f, 0.34f);

		P.CockpitCamLoc = FVector(355.f, -62.f, 238.f);
		P.CockpitCamPitch = -10.5f;
		P.CockpitCamFov = 98.f;

		P.PillarBaseX = 418.f;
		P.PillarTopX = 402.f;
		P.PillarBaseY = 114.f;
		P.PillarTopY = 108.f;
		P.PillarBaseZ = 196.f;
		P.PillarTopZ = 284.f;
		P.PillarThicknessCm = 7.2f;
		P.PillarTrimColor = FLinearColor(0.16f, 0.17f, 0.19f);

		P.OuterMirrorLocL = FVector(402.f, -138.f, 224.f);
		P.OuterMirrorLocR = FVector(402.f, 138.f, 224.f);
		P.OuterMirrorSizeCm = FVector(10.f, 20.f, 34.f);
		P.InteriorMirrorLoc = FVector(400.f, 0.f, 268.f);

		P.ChaseArmLengthCm = 1220.f;
		P.ChaseArmOffset = FVector(-60.f, 0.f, 260.f);
		P.ChaseArmPitchDeg = -14.f;
		P.MirrorCaptureLocL = FVector(402.f, -142.f, 224.f);
		P.MirrorCaptureLocR = FVector(402.f, 142.f, 224.f);
		P.MirrorCaptureLocI = FVector(-448.f, 0.f, 240.f);

		P.HeadlightLocL = FVector(458.f, -90.f, 82.f);
		P.HeadlightLocR = FVector(458.f, 90.f, 82.f);
		P.TaillightGlowLoc = FVector(-462.f, 0.f, 74.f);

		P.RootBoxExtent = FVector(445.f, 122.f, 80.f);
		P.RoofHullExtent = FVector(315.f, 120.f, 95.f);
		P.RoofHullRelLoc = FVector(-110.f, 0.f, 110.f);
		P.MassKg = 9500.f;
		P.AxleCount = 3;
		P.AxleX[0] = 320.f; P.AxleX[1] = -180.f; P.AxleX[2] = -325.f;
		P.HalfTrackCm = 118.f;
		P.WheelRadiusCm = 44.f;
		P.WheelMeshScale = 1.0f;
		P.WheelbaseM = 5.0f;
		P.DriveMode = 1; // 后双桥驱动
		P.BaseTireFriction = 1.05f;
		P.AntiRollFactor = 0.28f;

		P.bDieselTorqueCurve = true;
		P.MaxTorqueNm = 920.f;
		P.IdleRpm = 650.f;
		P.MaxRpm = 2800.f;
		P.RedlineRpm = 2300.f;
		P.FinalDriveRatio = 4.65f;
		P.FrontalAreaM2 = 7.40f;
		P.AeroDragCoeff = 0.68f;
		P.MaxBrakeTorqueNm = 36000.f;
		P.HandbrakeTorqueNm = 22000.f;
		P.bAirBrake = true;
		P.bHeavyDieselAudio = true;

		P.EffectiveHalfWidthM = 1.24f;
		P.StopLineRefDistM = 2.60f;
		P.SightPullOverDistM = 10.5f;
		P.SightLaneCenterDistM = 12.5f;
		P.SightLeftWheelDistM = 9.0f;

		P.SightTip_PullOver = TEXT("B2重卡平头高视野(齐线2.6m)：车身宽2.48m，盯紧右侧立镜避免后轮蹭路沿。");
		P.SightTip_General = TEXT("三轴重卡注意内轮差！转弯晚打大弯，气刹提前轻点减速，留意0.80MPa气压表。");
		P.LightSchemeTitle = TEXT("商用车：四联翘板总开关 + 组合大拨杆");
		P.MainSwitchGuide = TEXT("仪表台左排大号翘板：示廓 / 近光 / 雾灯 / 双闪，气刹重卡低转高扭");
		P.FlashBeamGuide = TEXT("左组合大拨杆前推=远光常亮；向怀里连抬2下=播闪光灯（远近交替）");
		P.LightExamOptionTexts[0] = TEXT("[1] 近光灯：按下仪表台[近光]大号翘板");
		P.LightExamOptionTexts[1] = TEXT("[2] 远光灯：近光翘板开启 + 组合拨杆前推");
		P.LightExamOptionTexts[2] = TEXT("[3] 远近交替：组合大拨杆向怀里连抬2下");
		P.LightExamOptionTexts[3] = TEXT("[4] 示廓+双闪：按下[示廓]与[双闪]翘板");
		P.LightExamOptionTexts[4] = TEXT("[5] 雾灯+双闪：按下[雾灯]与[双闪]翘板");
		return P;
	}();

	static const FVehicleModelProfile LargeBus = []()
	{
		FVehicleModelProfile P;
		P.Model = EExamVehicleModel::A1_LargeBus;
		P.LicenseClass = ELicenseClass::A1_Bus;
		P.BodyGroup = EVehicleBodyGroup::LargeBus;
		P.LightScheme = ELightControlScheme::CommercialRockerAndStalk;
		P.DisplayName = TEXT("宇通/金龙 大型客车");
		P.ShortTag = TEXT("A1大客·气刹");
		P.LicenseBadge = TEXT("A1大客");
		P.RoofSignText = TEXT("A1教练");
		P.DefaultPaintColor = FLinearColor(0.12f, 0.42f, 0.78f);
		P.bShowHoodInCockpit = false;

		P.RoofSignLoc = FVector(395.f, 0.f, 314.f);
		P.SteeringWheelLoc = FVector(368.f, -50.f, 184.f);
		P.SteeringWheelPitchDeg = -54.f;
		P.SteeringWheelScale = 1.28f;
		P.bShowHeavyDashBoard = true;
		P.HeavyDashLoc = FVector(404.f, 0.f, 152.f);
		P.HeavyDashScale = FVector(0.88f, 2.24f, 0.36f);

		P.CockpitCamLoc = FVector(315.f, -50.f, 218.f);
		P.CockpitCamPitch = -9.5f;
		P.CockpitCamFov = 110.f;

		P.PillarBaseX = 458.f;
		P.PillarTopX = 442.f;
		P.PillarBaseY = 116.f;
		P.PillarTopY = 110.f;
		P.PillarBaseZ = 148.f;
		P.PillarTopZ = 268.f;
		P.PillarThicknessCm = 6.2f;
		P.PillarTrimColor = FLinearColor(0.14f, 0.16f, 0.20f);

		P.OuterMirrorLocL = FVector(448.f, -142.f, 208.f);
		P.OuterMirrorLocR = FVector(448.f, 142.f, 208.f);
		P.OuterMirrorSizeCm = FVector(10.f, 21.f, 36.f);
		P.InteriorMirrorLoc = FVector(438.f, 0.f, 256.f);

		P.ChaseArmLengthCm = 1260.f;
		P.ChaseArmOffset = FVector(-60.f, 0.f, 265.f);
		P.ChaseArmPitchDeg = -14.f;
		P.MirrorCaptureLocL = FVector(450.f, -148.f, 208.f);
		P.MirrorCaptureLocR = FVector(450.f, 148.f, 208.f);
		P.MirrorCaptureLocI = FVector(-486.f, 0.f, 224.f);

		P.HeadlightLocL = FVector(486.f, -90.f, 96.f);
		P.HeadlightLocR = FVector(486.f, 90.f, 96.f);
		P.TaillightGlowLoc = FVector(-488.f, 0.f, 98.f);

		P.RootBoxExtent = FVector(465.f, 122.f, 80.f);
		P.RoofHullExtent = FVector(440.f, 118.f, 95.f);
		P.RoofHullRelLoc = FVector(-10.f, 0.f, 110.f);
		P.MassKg = 11000.f;
		P.AxleCount = 2;
		P.AxleX[0] = 285.f; P.AxleX[1] = -245.f; P.AxleX[2] = 0.f;
		P.HalfTrackCm = 116.f;
		P.WheelRadiusCm = 44.f;
		P.WheelMeshScale = 1.0f;
		P.WheelbaseM = 5.30f;
		P.DriveMode = 1; // 后驱大巴
		P.BaseTireFriction = 1.08f;
		P.AntiRollFactor = 0.30f;

		P.bDieselTorqueCurve = true;
		P.MaxTorqueNm = 1050.f;
		P.IdleRpm = 600.f;
		P.MaxRpm = 2600.f;
		P.RedlineRpm = 2150.f;
		P.FinalDriveRatio = 4.45f;
		P.FrontalAreaM2 = 7.20f;
		P.AeroDragCoeff = 0.58f;
		P.MaxBrakeTorqueNm = 42000.f;
		P.HandbrakeTorqueNm = 24000.f;
		P.bAirBrake = true;
		P.bHeavyDieselAudio = true;

		P.EffectiveHalfWidthM = 1.24f;
		P.StopLineRefDistM = 2.20f;
		P.SightPullOverDistM = 10.0f;
		P.SightLaneCenterDistM = 12.2f;
		P.SightLeftWheelDistM = 8.8f;

		P.SightTip_PullOver = TEXT("A1大客车全景平头(齐线2.2m)：前悬长1.9m，过停止线前早点刹并看右兔耳镜贴边。");
		P.SightTip_General = TEXT("大型客车轴距5.3m：弯道防内轮差扫沿，气刹轻柔和缓保证乘客平稳。");
		P.LightSchemeTitle = TEXT("大客车：四联翘板总开关 + 组合大拨杆");
		P.MainSwitchGuide = TEXT("仪表台大号翘板总开关排：示廓 / 近光 / 雾灯 / 双闪，配有兔耳双立镜");
		P.FlashBeamGuide = TEXT("左组合大拨杆前推=远光常亮；向怀里连抬2下=播闪光灯（远近交替）");
		P.LightExamOptionTexts[0] = TEXT("[1] 近光灯：按下仪表台[近光]大号翘板");
		P.LightExamOptionTexts[1] = TEXT("[2] 远光灯：近光翘板开启 + 组合拨杆前推");
		P.LightExamOptionTexts[2] = TEXT("[3] 远近交替：组合大拨杆向怀里连抬2下");
		P.LightExamOptionTexts[3] = TEXT("[4] 示廓+双闪：按下[示廓]与[双闪]翘板");
		P.LightExamOptionTexts[4] = TEXT("[5] 雾灯+双闪：按下[雾灯]与[双闪]翘板");
		return P;
	}();

	static const FVehicleModelProfile MilMengshi = []()
	{
		FVehicleModelProfile P;
		P.Model = EExamVehicleModel::Mil_Mengshi;
		P.LicenseClass = ELicenseClass::Military;
		P.BodyGroup = EVehicleBodyGroup::MilitaryOffroad;
		P.LightScheme = ELightControlScheme::MilitaryBlackoutPanel;
		P.DisplayName = TEXT("东风猛士 军用战术指挥车");
		P.ShortTag = TEXT("军照·猛士");
		P.LicenseBadge = TEXT("军照");
		P.RoofSignText = TEXT("军训指挥");
		P.DefaultPaintColor = FLinearColor(0.20f, 0.27f, 0.16f);
		P.bMatteMilitaryPaint = true;
		P.bShowHoodInCockpit = true;

		P.RoofSignLoc = FVector(-15.f, 0.f, 206.f);
		P.SteeringWheelLoc = FVector(34.f, -42.f, 138.f);
		P.SteeringWheelPitchDeg = -34.f;
		P.SteeringWheelScale = 1.08f;
		P.bShowHeavyDashBoard = true;
		P.HeavyDashLoc = FVector(64.f, 0.f, 124.f);
		P.HeavyDashScale = FVector(0.46f, 1.82f, 0.28f);

		P.CockpitCamLoc = FVector(-6.f, -42.f, 162.f);
		P.CockpitCamPitch = -8.0f;
		P.CockpitCamFov = 98.f;

		P.PillarBaseX = 92.f;
		P.PillarTopX = 66.f;
		P.PillarBaseY = 94.f;
		P.PillarTopY = 88.f;
		P.PillarBaseZ = 132.f;
		P.PillarTopZ = 186.f;
		P.PillarThicknessCm = 6.2f;
		P.PillarTrimColor = FLinearColor(0.18f, 0.24f, 0.15f);

		P.HoodBackX = 88.f;
		P.HoodFrontX = 220.f;
		P.HoodHeightZ = 130.f;
		P.HoodSlopePitch = -2.0f;
		P.HoodHalfWidthY = 88.f;

		P.OuterMirrorLocL = FVector(60.f, -118.f, 150.f);
		P.OuterMirrorLocR = FVector(74.f, 114.f, 150.f);
		P.OuterMirrorSizeCm = FVector(9.5f, 22.f, 19.f);
		P.InteriorMirrorLoc = FVector(52.f, 0.f, 176.f);

		P.ChaseArmLengthCm = 780.f;
		P.ChaseArmOffset = FVector(-40.f, 0.f, 155.f);
		P.ChaseArmPitchDeg = -12.f;
		P.MirrorCaptureLocL = FVector(64.f, -124.f, 150.f);
		P.MirrorCaptureLocR = FVector(64.f, 124.f, 150.f);
		P.MirrorCaptureLocI = FVector(-240.f, 0.f, 175.f);

		P.HeadlightLocL = FVector(232.f, -72.f, 95.f);
		P.HeadlightLocR = FVector(232.f, 72.f, 95.f);
		P.TaillightGlowLoc = FVector(-250.f, 0.f, 88.f);

		P.RootBoxExtent = FVector(230.f, 104.f, 72.f);
		P.RoofHullExtent = FVector(150.f, 96.f, 62.f);
		P.RoofHullRelLoc = FVector(-20.f, 0.f, 78.f);
		P.MassKg = 3200.f;
		P.AxleCount = 2;
		P.AxleX[0] = 145.f; P.AxleX[1] = -140.f; P.AxleX[2] = 0.f;
		P.HalfTrackCm = 94.f;
		P.WheelRadiusCm = 38.5f;
		P.WheelMeshScale = 0.875f;
		P.WheelbaseM = 2.85f;
		P.DriveMode = 2; // 4x4 全时四驱
		P.BaseTireFriction = 1.25f;
		P.AntiRollFactor = 0.25f;

		P.bDieselTorqueCurve = true;
		P.MaxTorqueNm = 480.f;
		P.IdleRpm = 720.f;
		P.MaxRpm = 3600.f;
		P.RedlineRpm = 3100.f;
		P.FinalDriveRatio = 4.30f;
		P.FrontalAreaM2 = 3.65f;
		P.AeroDragCoeff = 0.56f;
		P.MaxBrakeTorqueNm = 12500.f;
		P.HandbrakeTorqueNm = 7800.f;
		P.bAirBrake = false;
		P.bHeavyDieselAudio = true;
		P.bMilitaryBlackoutCapable = true;

		P.EffectiveHalfWidthM = 1.06f;
		P.StopLineRefDistM = 4.20f;
		P.SightPullOverDistM = 11.8f;
		P.SightLaneCenterDistM = 13.8f;
		P.SightLeftWheelDistM = 10.0f;

		P.SightTip_PullOver = TEXT("猛士硬派方机盖(齐线4.2m)：视野高挑阔朗，军绿宽机盖棱角直对白线，靠边利落。");
		P.SightTip_General = TEXT("4×4全时四驱军用指挥车：示廓档可启用防空微光管制灯，切近/远光恢复常态强照明。");
		P.LightSchemeTitle = TEXT("军用战术灯光：金属防误触拨片盒 + 防空管制");
		P.MainSwitchGuide = TEXT("金属拨片：[防空微光管制] / [常态大灯] / [防雾灯] / [战术双闪]");
		P.FlashBeamGuide = TEXT("左拨杆前推=远光常亮；向怀里连抬2下=播闪光灯（远近交替）");
		P.LightExamOptionTexts[0] = TEXT("[1] 近光灯：拨上[常态大灯]金属拨片");
		P.LightExamOptionTexts[1] = TEXT("[2] 远光灯：常态大灯 + 左拨杆前推");
		P.LightExamOptionTexts[2] = TEXT("[3] 远近交替：左拨杆向怀里连抬2下");
		P.LightExamOptionTexts[3] = TEXT("[4] 防空+双闪：开启[防空管制]与[双闪]");
		P.LightExamOptionTexts[4] = TEXT("[5] 雾灯+双闪：拨上[防雾灯]与[双闪]拨片");
		return P;
	}();

	static const FVehicleModelProfile MilTacTruck = []()
	{
		FVehicleModelProfile P;
		P.Model = EExamVehicleModel::Mil_TacTruck;
		P.LicenseClass = ELicenseClass::Military;
		P.BodyGroup = EVehicleBodyGroup::MilitaryTruck;
		P.LightScheme = ELightControlScheme::MilitaryBlackoutPanel;
		P.DisplayName = TEXT("陕汽/解放 6×6军用战术卡车");
		P.ShortTag = TEXT("军照·6×6军卡");
		P.LicenseBadge = TEXT("军照");
		P.RoofSignText = TEXT("军训重卡");
		P.DefaultPaintColor = FLinearColor(0.20f, 0.27f, 0.16f);
		P.bMatteMilitaryPaint = true;
		P.bShowHoodInCockpit = false;

		P.RoofSignLoc = FVector(325.f, 0.f, 336.f);
		P.SteeringWheelLoc = FVector(389.f, -62.f, 204.f);
		P.SteeringWheelPitchDeg = -52.f;
		P.SteeringWheelScale = 1.28f;
		P.bShowHeavyDashBoard = true;
		P.HeavyDashLoc = FVector(415.f, 0.f, 186.f);
		P.HeavyDashScale = FVector(0.55f, 2.26f, 0.34f);

		P.CockpitCamLoc = FVector(355.f, -62.f, 238.f);
		P.CockpitCamPitch = -10.5f;
		P.CockpitCamFov = 98.f;

		P.PillarBaseX = 418.f;
		P.PillarTopX = 402.f;
		P.PillarBaseY = 114.f;
		P.PillarTopY = 108.f;
		P.PillarBaseZ = 196.f;
		P.PillarTopZ = 284.f;
		P.PillarThicknessCm = 7.2f;
		P.PillarTrimColor = FLinearColor(0.18f, 0.24f, 0.15f);

		P.OuterMirrorLocL = FVector(402.f, -138.f, 224.f);
		P.OuterMirrorLocR = FVector(402.f, 138.f, 224.f);
		P.OuterMirrorSizeCm = FVector(10.f, 20.f, 34.f);
		P.InteriorMirrorLoc = FVector(400.f, 0.f, 268.f);

		P.ChaseArmLengthCm = 1240.f;
		P.ChaseArmOffset = FVector(-60.f, 0.f, 262.f);
		P.ChaseArmPitchDeg = -14.f;
		P.MirrorCaptureLocL = FVector(402.f, -142.f, 224.f);
		P.MirrorCaptureLocR = FVector(402.f, 142.f, 224.f);
		P.MirrorCaptureLocI = FVector(-456.f, 0.f, 240.f);

		P.HeadlightLocL = FVector(458.f, -90.f, 82.f);
		P.HeadlightLocR = FVector(458.f, 90.f, 82.f);
		P.TaillightGlowLoc = FVector(-462.f, 0.f, 74.f);

		P.RootBoxExtent = FVector(445.f, 122.f, 80.f);
		P.RoofHullExtent = FVector(315.f, 120.f, 95.f);
		P.RoofHullRelLoc = FVector(-110.f, 0.f, 110.f);
		P.MassKg = 10500.f;
		P.AxleCount = 3;
		P.AxleX[0] = 320.f; P.AxleX[1] = -180.f; P.AxleX[2] = -325.f;
		P.HalfTrackCm = 118.f;
		P.WheelRadiusCm = 44.f;
		P.WheelMeshScale = 1.0f;
		P.WheelbaseM = 5.0f;
		P.DriveMode = 2; // 6x6 全轮驱动
		P.BaseTireFriction = 1.12f;
		P.AntiRollFactor = 0.28f;

		P.bDieselTorqueCurve = true;
		P.MaxTorqueNm = 1100.f;
		P.IdleRpm = 650.f;
		P.MaxRpm = 2800.f;
		P.RedlineRpm = 2300.f;
		P.FinalDriveRatio = 4.85f;
		P.FrontalAreaM2 = 7.60f;
		P.AeroDragCoeff = 0.72f;
		P.MaxBrakeTorqueNm = 40000.f;
		P.HandbrakeTorqueNm = 24000.f;
		P.bAirBrake = true;
		P.bHeavyDieselAudio = true;
		P.bMilitaryBlackoutCapable = true;

		P.EffectiveHalfWidthM = 1.24f;
		P.StopLineRefDistM = 2.60f;
		P.SightPullOverDistM = 10.5f;
		P.SightLaneCenterDistM = 12.5f;
		P.SightLeftWheelDistM = 9.0f;

		P.SightTip_PullOver = TEXT("6×6军用战术重卡(齐线2.6m)：高坐姿观察右侧立镜，气刹缓停避免重货前冲。");
		P.SightTip_General = TEXT("6×6全驱运兵卡车：示廓档启用防空微光管制灯，转弯留意内轮差与0.80MPa气压表。");
		P.LightSchemeTitle = TEXT("军用战术灯光：金属防误触拨片盒 + 防空管制");
		P.MainSwitchGuide = TEXT("金属拨片：[防空微光管制] / [常态大灯] / [防雾灯] / [战术双闪]");
		P.FlashBeamGuide = TEXT("左拨杆前推=远光常亮；向怀里连抬2下=播闪光灯（远近交替）");
		P.LightExamOptionTexts[0] = TEXT("[1] 近光灯：拨上[常态大灯]金属拨片");
		P.LightExamOptionTexts[1] = TEXT("[2] 远光灯：常态大灯 + 左拨杆前推");
		P.LightExamOptionTexts[2] = TEXT("[3] 远近交替：左拨杆向怀里连抬2下");
		P.LightExamOptionTexts[3] = TEXT("[4] 防空+双闪：开启[防空管制]与[双闪]");
		P.LightExamOptionTexts[4] = TEXT("[5] 雾灯+双闪：拨上[防雾灯]与[双闪]拨片");
		return P;
	}();

	switch (Model)
	{
	case EExamVehicleModel::Kia_Forte:      return Kia;
	case EExamVehicleModel::Citroen_Elysee: return Citroen;
	case EExamVehicleModel::B2_HeavyTruck:  return HeavyTruck;
	case EExamVehicleModel::A1_LargeBus:    return LargeBus;
	case EExamVehicleModel::Mil_Mengshi:    return MilMengshi;
	case EExamVehicleModel::Mil_TacTruck:   return MilTacTruck;
	default:                                return VW;
	}
}
