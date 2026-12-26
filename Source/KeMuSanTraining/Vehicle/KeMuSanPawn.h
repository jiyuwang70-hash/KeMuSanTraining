// 科目三考试车 Pawn：手动挡 / 自动挡 Chaos 动态车辆 + 真实光学后视镜系统 + 第一人称座舱
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "ExamTypes.h"
#include "VehiclePowertrain.h"
#include "VehicleModelCatalog.h"
#include "KeMuSanPawn.generated.h"

class USpringArmComponent;
class UCameraComponent;
class UStaticMeshComponent;
class UBoxComponent;
class UVehicleDynamicsComponent;
class UVehicleDamageComponent;
class UVehicleVfxComponent;
class UDummyInjurySensorComponent;
class UMaterialInstanceDynamic;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class USpotLightComponent;
class UPointLightComponent;

UCLASS()
class KEMUSANTRAINING_API AKeMuSanPawn : public APawn
{
	GENERATED_BODY()

public:
	AKeMuSanPawn();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	// ---- 变速箱模式 ----
	void SetTransmission(ETransmissionType InType) { Transmission = InType; }
	ETransmissionType GetTransmissionType() const { return Transmission; }

	// ---- 基础驾驶输入 ----
	void AxisThrottle(float V);
	void AxisBrake(float V);
	void AxisSteer(float V);
	void ToggleHandbrake();
	void ToggleSeatbelt();
	void ToggleHazard();
	void ToggleFogLamp();
	void CycleLights();
	void FlashHighBeam();
	void ToggleLeftSignal();
	void ToggleRightSignal();
	void PressHorn();
	void ReleaseHorn();
	void NotifyHeadCheck();
	void SelectGear(int32 GearIndex); // 0=N 1=R 2..6=1..5挡
	void CycleGearAuto();  // P/R/N/D cycle for auto

	// ---- 一键原厂换漆 & 自由练习专属氮气涡轮 ----
	void CyclePaintColor();
	int32 GetPaintIndex() const { return CurrentPaintIndex; }
	const TCHAR* GetCurrentPaintName() const;
	FLinearColor GetCurrentPaintColor() const;
	void SetTurboBoostHeld(bool bHeld);
	bool IsTurboBoostActive() const { return bTurboActive; }
	float GetHeadlightSpotIntensity() const;

	// ---- 驾校看点辅助与雨天实体雨刮器（X 键三态循环：0=关 / 1=经典标点 / 2=标点+口诀详解） ----
	void CycleSightPointMode();
	void SetSightPointMode(int32 Mode);
	int32 GetSightPointMode() const { return SightPointMode; }

	// ---- 假人生物力学传感器伤情 HUD（I 键三态循环：0=关 / 1=紧凑遥测 / 2=法医详单） ----
	void CycleInjuryHudMode();
	void SetInjuryHudMode(int32 Mode);
	int32 GetInjuryHudMode() const { return InjuryHudMode; }
	UDummyInjurySensorComponent* GetInjurySensor() const { return InjurySensor; }
	void TriggerPedestrianInjury(float SpeedKmh);
	bool IsDriverDummyVisible() const;
	float GetWiperAngleDeg() const { return WiperSwingDeg; }
	FVector GetSightWorldTarget_PullOver30cm() const;
	FVector GetSightWorldTarget_LaneCenterRight() const;
	FVector GetSightWorldTarget_LeftWheelSafe() const;
	FVector GetSightWorldTarget_StopLine() const;

	// ---- 多车型切换与灯光操控机构（U 键循环：一汽-大众 / 东风悦达起亚 / 雪铁龙爱丽舍） ----
	void SetVehicleModel(EExamVehicleModel InModel, bool bLog = true);
	void CycleVehicleModel();
	EExamVehicleModel GetVehicleModel() const { return CurrentVehicleModel; }
	const FVehicleModelProfile& GetVehicleModelProfile() const;
	ELightControlScheme GetLightControlScheme() const;

	// 夜间灯光模拟考试作答时同步驱动真实 3D 旋钮/拨杆与车头灯束（1近光 2远光 3远近交替 4示廓+双闪 5雾灯+双闪）
	void ApplyLightExamAction(int32 Answer);
	void NotifyLightControlAction(const FString& Text);

	// 供 HUD 与自动化测试查询 3D 座舱实体与灯光机构动作状态
	float GetLightStalkPitchDeg() const { return LightStalkPitchDeg; }
	float GetLightStalkYawDeg() const { return LightStalkYawDeg; }
	float GetLightStalkTwistDeg() const { return LightStalkTwistDeg; }
	float GetLightStalkFogDeg() const { return LightStalkFogDeg; }
	float GetDashKnobAngleDeg() const { return DashKnobAngleDeg; }
	float GetDashKnobPullCm() const { return DashKnobPullCm; }
	bool IsDashLightKnobVisible() const;
	bool IsCommercialRockerVisible() const;
	bool IsMilitarySwitchPanelVisible() const;
	bool IsMilitaryBlackoutActive() const;
	float GetAirBrakePressureMPa() const { return AirBrakePressureMPa; }
	int32 GetActiveWheelCount() const;
	float GetCurrentMaxRpm() const { return EngineConfig.MaxRpm; }
	float GetCurrentChaseArmLengthCm() const;
	bool IsFlashPulseLit() const { return bFlashPulseLit; }
	float GetLightActionHudTimer() const { return LightActionHudTimer; }
	const FString& GetLastLightActionText() const { return LastLightActionText; }
	FVector GetCockpitPillarLWorldCenter() const;
	FVector GetCockpitPillarRWorldCenter() const;
	FVector GetCockpitMirrorLWorldCenter() const;
	FVector GetCockpitMirrorRWorldCenter() const;
	FVector GetCockpitInteriorMirrorWorldCenter() const;

	// ---- 视角切换（第一人称座舱 / 第三人称追尾） ----
	void ToggleCameraView();
	bool IsCockpitView() const { return bCockpitView; }

	// ---- 后视镜光学物理与微调系统 ----
	void ToggleMirrorAdjustMode();
	void CycleActiveMirror();
	void AdjustActiveMirror(float DeltaPitch, float DeltaYaw);
	void ResetActiveMirrorToStandard();
	void ResetAllMirrorsToStandard();

	bool IsMirrorAdjustMode() const { return bMirrorAdjustMode; }
	EMirrorType GetActiveMirror() const { return ActiveMirror; }
	const FMirrorOpticalState& GetMirrorState(EMirrorType Type) const;
	UTextureRenderTarget2D* GetMirrorRenderTarget(EMirrorType Type) const;
	void UpdateMirrorOptics();

	// ---- 状态查询 ----
	float GetSpeedMs() const { return SpeedMs; }
	float GetSpeedKmh() const { return SpeedMs * 3.6f; }
	EGear GetGear() const { return Gear; }
	bool IsHandbrakeOn() const { return bHandbrake; }
	bool IsHandbrakeEngaged() const { return bHandbrake; }
	bool IsSeatbeltOn() const { return bSeatbelt; }
	bool IsSeatbeltFastened() const { return bSeatbelt; }
	bool IsLowBeamOn() const { return bLowBeam; }
	bool IsHighBeamOn() const { return bHighBeam; }
	bool IsFogLampOn() const { return bFogLamp; }
	bool IsOutlineOn() const { return bOutline; }
	bool IsHazardOn() const { return bHazard; }
	bool IsLeftSignalOn() const { return bLeftSignal; }
	bool IsRightSignalOn() const { return bRightSignal; }
	bool IsHornHeld() const { return bHornHeld; }
	bool IsStalled() const { return bStalled; }
	bool IsFlashHigh() const { return bFlashHigh; }
	float GetEngineRpm() const { return EngineRpm; }
	float GetYawDeg() const { return YawDeg; }
	float GetSteeringAngleDeg() const { return SteeringAngleDeg; }
	float GetThrottle() const { return ThrottleInput; }
	float GetThrottleInput() const { return ThrottleInput; }
	float GetSmoothedThrottle() const { return SmoothedThrottle; }
	float GetClutchEngagement() const { return PowertrainState.ClutchEngagement; }
	bool IsAbsActive() const { return PowertrainState.bAbsActive; }
	float GetMaxSlipAngleDeg() const;
	float GetDamagePercent() const;
	void SetDrivable(bool bInDrivable) { bDrivable = bInDrivable; }
	bool IsDrivable() const { return bDrivable; }
	float GetBrake() const { return BrakeInput; }
	float GetBrakeInput() const { return BrakeInput; }
	float GetSteeringInput() const { return SteeringInput; }
	float GetLastHeadCheckTime() const { return LastHeadCheckTime; }
	float GetHeadCheckTimer() const { return HeadCheckTimer; }

	// 复位到起点（开始新一局考试）
	void ResetVehicle(const FVector& Loc, const FRotator& Rot);

	// 强制停车（驶出路线终点时）
	void ForceStop();

	// 供展示测试专用：设置绝对位置与朝向，并同步内部 YawDeg 与物理速度，关闭驾驶输入；悬挂/重力继续工作
	void SetTestPose(const FVector& LocCm, const FRotator& Rot);

	// 调试俯视视角（自动测试用）
	void ApplyDebugCamera();

protected:
	// ---- 变速箱 ----
	ETransmissionType Transmission = ETransmissionType::Manual;

	// ---- 视觉组件 ----
	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UBoxComponent* Root = nullptr;
public:
 UBoxComponent* GetPhysicsBody() const { return Root; }
 UVehicleDamageComponent* GetDamage() const { return Damage; }
 UVehicleDynamicsComponent* GetDynamics() const { return Dynamics; }
 UVehicleVfxComponent* GetVfx() const { return Vfx; }
 void AddCameraShake(float Intensity);
 bool IsOverturned() const;
 float GetLastVehicleHitTime() const { return LastVehicleHitTime; }
 float GetLastObstacleHitTime() const { return LastObstacleHitTime; }
 bool IsSkidding() const;
 float GetWheelTravelRadians() const;
protected:
 UPROPERTY() UVehicleDynamicsComponent* Dynamics=nullptr;
 UPROPERTY() UVehicleDamageComponent* Damage=nullptr;
 UPROPERTY() UVehicleVfxComponent* Vfx=nullptr;
 UPROPERTY() UDummyInjurySensorComponent* InjurySensor=nullptr;
 float CameraShakeIntensity = 0.f;
 float LastVehicleHitTime=-1000.f;
 float LastObstacleHitTime=-1000.f;
 float LastModelSwitchTime=-1000.f;
 UFUNCTION() void OnVehicleHit(UPrimitiveComponent* HitComponent,AActor* OtherActor,UPrimitiveComponent* OtherComponent,FVector NormalImpulse,const FHitResult& Hit);
 void ApplyPhysicalDrive(float Dt,float BeforeSpeed,float DesiredYawRate);

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* Body = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* Cabin = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* Dashboard = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* SteeringWheel = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* WheelFL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* WheelFR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* WheelRL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* WheelRR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* RimFL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* RimFR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* RimRL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* RimRR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* RoofSignBase = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* RoofSignBox = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	class UWidgetComponent* RoofSignWidgetF = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	class UWidgetComponent* RoofSignWidgetR = nullptr;

	// ---- A1 大客车 / B2 重卡 / 军照猛士与 6×6 战术卡车 外部静态网格群（默认隐藏，NoCollision/NonDeformable） ----
	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* HeavyCabMesh = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* HeavyCargoMesh = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* BusBodyMesh = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* MilitaryVanMesh = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* MilitaryCargoMesh = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* HeavyWheels[6] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	USceneComponent* MilitaryGearRoot = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* MilBullbarL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* MilBullbarR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* MilBullbarTop = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* MilAntenna = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* MilBlackoutHoodL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* MilBlackoutHoodR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* MilRoofBeacon = nullptr;

	// 军照猛士实心哑光军绿装甲隆起机盖（封堵 Brabus G900 源模型机盖中段透明窗）
	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* MilArmorHood = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Fleet")
	UStaticMeshComponent* MilArmorHoodRib = nullptr;

	// 重型/大客/军用第一人称专属仪表台托板
	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* HeavyCockpitDash = nullptr;

	// 商用车（B2重卡 / A1大客）3D 四联翘板开关排
	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	USceneComponent* CommercialRockerRoot = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* RockerPanelBase = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* RockerSwitches[4] = { nullptr, nullptr, nullptr, nullptr };

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* RockerLedStrips[4] = { nullptr, nullptr, nullptr, nullptr };

	// 军照（猛士 / 6×6军卡）3D 金属防误触拨片开关盒
	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	USceneComponent* MilitarySwitchRoot = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* MilSwitchBox = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* MilSwitchGuard = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* MilToggleSwitches[4] = { nullptr, nullptr, nullptr, nullptr };

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* MilToggleLeds[4] = { nullptr, nullptr, nullptr, nullptr };

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* LightFL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* LightFR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* TailL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* TailR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* SigL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Vehicle")
	UStaticMeshComponent* SigR = nullptr;

	// 追尾摄像机
	UPROPERTY(VisibleAnywhere, Category = "Camera")
	USpringArmComponent* SpringArm = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	UCameraComponent* Camera = nullptr;

	// 第一人称主驾座舱摄像机
	UPROPERTY(VisibleAnywhere, Category = "Camera")
	UCameraComponent* CockpitCamera = nullptr;

	// 真实光学后视镜捕获组件
	UPROPERTY(VisibleAnywhere, Category = "Mirror")
	USceneCaptureComponent2D* LeftMirrorCapture = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Mirror")
	USceneCaptureComponent2D* RightMirrorCapture = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Mirror")
	USceneCaptureComponent2D* InteriorMirrorCapture = nullptr;

	// 渲染纹理
	UPROPERTY(Transient)
	UTextureRenderTarget2D* LeftMirrorTarget = nullptr;

	UPROPERTY(Transient)
	UTextureRenderTarget2D* RightMirrorTarget = nullptr;

	UPROPERTY(Transient)
	UTextureRenderTarget2D* InteriorMirrorTarget = nullptr;

	// ---- 动态材质 ----
	UMaterialInstanceDynamic* TailMatL = nullptr;
	UMaterialInstanceDynamic* TailMatR = nullptr;
	UMaterialInstanceDynamic* SigMatL = nullptr;
	UMaterialInstanceDynamic* SigMatR = nullptr;
	UMaterialInstanceDynamic* LightMatL = nullptr;
	UMaterialInstanceDynamic* LightMatR = nullptr;

	UPROPERTY()
	TArray<TObjectPtr<UMaterialInstanceDynamic>> BodyPaintMats;

	// ---- 真实前照灯与尾灯照明（白天自动关闭，零开销） ----
	UPROPERTY(VisibleAnywhere, Category = "Lights")
	USpotLightComponent* HeadlightSpotL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Lights")
	USpotLightComponent* HeadlightSpotR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Lights")
	UPointLightComponent* TaillightGlow = nullptr;

	// ---- 3D 实体双雨刮器与驾校固定贴标（NonDeformable / NoCollision） ----
	UPROPERTY(VisibleAnywhere, Category = "SightPoints")
	USceneComponent* WiperPivotL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "SightPoints")
	USceneComponent* WiperPivotR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "SightPoints")
	UStaticMeshComponent* DashMarker30cm = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "SightPoints")
	UStaticMeshComponent* DashMarkerCenter = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "SightPoints")
	UStaticMeshComponent* DashMarkerLeft = nullptr;

	// ---- 3D 实体座舱骨架（A 柱/顶梁/门沿/转向柱）、三面实时后视镜、车型机盖与可动灯光旋钮/拨杆 ----
	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitPillarL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitPillarR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitRoofHeader = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitSunVisorL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitSunVisorR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitDoorSillL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitDoorSillR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* SteeringColumnShroud = nullptr;

	// 车内中央实体后视镜（常显）
	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitInteriorMirrorArm = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitInteriorMirrorHousing = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitInteriorMirrorGlass = nullptr;

	// 左/右车外实体后视镜（第一人称专属，防止与第三人称外壳重影）
	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	USceneComponent* CockpitMirrorPivotL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitMirrorMountL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitMirrorHousingL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitMirrorGlassL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	USceneComponent* CockpitMirrorPivotR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitMirrorMountR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitMirrorHousingR = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitMirrorGlassR = nullptr;

	// 车型专属前机盖与双棱筋（第一人称专属）
	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitHoodPanel = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitHoodRidgeL = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* CockpitHoodRidgeR = nullptr;

	// 左灯光/转向拨杆（常显，支持转向/前推远光/向怀里拉闪灯/韩系法系双旋环转动）
	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	USceneComponent* LightStalkPivot = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* LightStalkShaft = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* LightStalkTwistRing = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* LightStalkTwistDot = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* LightStalkFogRing = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* LightStalkFogDot = nullptr;

	// 右雨刮拨杆（雨天上拨）
	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	USceneComponent* WiperStalkPivot = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* WiperStalkShaft = nullptr;

	// 德系大众专属：仪表台左下圆形灯光总控旋钮 + 韩系/法系无旋钮空白饰板
	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* DashLightKnobBase = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	USceneComponent* DashLightKnobDialPivot = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* DashLightKnobDial = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* DashLightKnobPointer = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* DashLightKnobDotOff = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* DashLightKnobDotOutline = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* DashLightKnobDotLow = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Cockpit")
	UStaticMeshComponent* DashBlankPlate = nullptr;

	UPROPERTY()
	TArray<TObjectPtr<UPrimitiveComponent>> CockpitHiddenFromMirrors;

	UPROPERTY()
	TArray<TObjectPtr<USceneComponent>> CockpitOnlyComps;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> PillarMatInst = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MirrorGlassMatL = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MirrorGlassMatR = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MirrorGlassMatI = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> StalkTwistDotMat = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> StalkFogDotMat = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> DashKnobPointerMat = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> DashKnobDotOutlineMat = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> DashKnobDotLowMat = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> CockpitHoodMat = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> CockpitHoodRidgeMat = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> HeavyCabPaintMat = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MilitaryVanPaintMat = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MilitaryCargoPaintMat = nullptr;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> RockerLedMats[4] = { nullptr, nullptr, nullptr, nullptr };

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> MilToggleLedMats[4] = { nullptr, nullptr, nullptr, nullptr };

	// ---- 车内 Hybrid III 撞击测试假人坐姿与 6 枚发光生物力学传感节点 ----
	UPROPERTY(VisibleAnywhere, Category = "Dummy")
	USceneComponent* DriverDummyRoot = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Dummy")
	USceneComponent* DummyTorsoPivot = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Dummy")
	USceneComponent* DummyHeadPivot = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Dummy")
	UStaticMeshComponent* DummySeatbeltStrap = nullptr;

	UPROPERTY(VisibleAnywhere, Category = "Dummy")
	UStaticMeshComponent* DummySensorNodes[6] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> DummySensorMats[6] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };

	int32 InjuryHudMode = 0;

	EExamVehicleModel CurrentVehicleModel = EExamVehicleModel::VW_Jetta;
	bool bChassisModifiedFromDefault = false;
	float AirBrakePressureMPa = 0.80f;
	float GasolineTorqueLUT[32] = {};
	float LightStalkYawDeg = 0.f;
	float LightStalkPitchDeg = 0.f;
	float LightStalkTwistDeg = 0.f;
	float LightStalkFogDeg = 0.f;
	float DashKnobAngleDeg = 0.f;
	float DashKnobPullCm = 0.f;
	float WiperStalkAngleDeg = 0.f;
	bool bFlashPulseLit = false;
	bool bDynamicsOffsetApplied = false;
	float LightActionHudTimer = 0.f;
	FString LastLightActionText;

	int32 SightPointMode = 0;
	float WiperSwingDeg = 0.f;

	int32 CurrentPaintIndex = 0;
	bool bTurboHeld = false;
	bool bTurboActive = false;
	float TurboFlameTimer = 0.f;
	float CurrentChaseFov = 75.f;

	// ---- 输入状态 ----
	float ThrottleInput = 0.f;
	float SmoothedThrottle = 0.f;
	float PrevThrottle = 0.f;
	float BrakeInput = 0.f;
	float SteeringInput = 0.f;
	bool bHandbrake = true;
	bool bSeatbelt = false;
	bool bDrivable = false;
	bool bLowBeam = false;
	bool bHighBeam = false;
	bool bFogLamp = false;
	bool bOutline = false;
	bool bHazard = false;
	bool bLeftSignal = false;
	bool bRightSignal = false;
	bool bHornHeld = false;

	// ---- 动力学状态 ----
	float SpeedMs = 0.f;
	float YawDeg = 0.f;
	float SteeringAngleDeg = 0.f;
	float EngineRpm = 900.f;
	EGear Gear = EGear::N;
	bool bStalled = false;
	float StallCooldown = 0.f;
	float SignalYawAccum = 0.f;
	float LastHeadCheckTime = -9999.f;
	float HeadCheckTimer = 0.f;
	bool bFlashHigh = false;
	float FlashHighTimer = 0.f;

	// ---- 动力总成状态 ----
	FVehicleEngineConfig EngineConfig;
	FVehicleGearboxConfig GearboxConfig;
	FVehiclePowertrainState PowertrainState;

	// ---- 视角与后视镜状态 ----
	bool bCockpitView = false;
	bool bMirrorAdjustMode = false;
	EMirrorType ActiveMirror = EMirrorType::Left;
	FMirrorOpticalState LeftMirrorState;
	FMirrorOpticalState RightMirrorState;
	FMirrorOpticalState InteriorMirrorState;

	// 轮流切片刷新控制（Round-Robin 30Hz 总频次，单面镜 ~10Hz）
	float MirrorCaptureTimer = 0.f;
	int32 NextMirrorToCapture = 0;
	void CaptureAllMirrorsImmediate();


	void UpdatePhysics(float DT);
	void UpdateVisuals(float DT);
	void ApplyVehicleModelProfile();
	void UpdateCockpitVisibility();
	void UpdateRoofSignText(const FString& Label);
	void InitMirrorGlassBindings();
};
