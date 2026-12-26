#include "TrafficActors.h"
#include "KeMuSanPawn.h"
#include "GameFramework/PlayerController.h"
#include "Components/BoxComponent.h"
#include "VehiclePhysicsCore.h"
#include "VehicleDynamicsComponent.h"
#include "VehicleDamageComponent.h"
#include "VehicleVfxComponent.h"
#include "DummyInjurySensorComponent.h"
#include "VehicleAssetRegistry.h"
#include "WeatherSystem.h"
#include "ProceduralMeshComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

#include "RoadLayout.h"

// ---------------------------------------------------------------------------
// AAICar
// ---------------------------------------------------------------------------
AAICar::AAICar()
{
	PrimaryActorTick.bCanEverTick = true;
	SetActorEnableCollision(true);
	SetActorHiddenInGame(true);

	PhysicsBody=CreateDefaultSubobject<UBoxComponent>(TEXT("Root"));
 UBoxComponent* Root=PhysicsBody;
 VehiclePhysics::Configure(Root,FVector(230,98,55),1500.f);
 Dynamics=CreateDefaultSubobject<UVehicleDynamicsComponent>(TEXT("Dynamics"));
 Damage=CreateDefaultSubobject<UVehicleDamageComponent>(TEXT("Damage"));
 Vfx=CreateDefaultSubobject<UVehicleVfxComponent>(TEXT("Vfx"));
 Root->OnComponentHit.AddDynamic(this,&AAICar::OnVehicleHit);
 Root->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterial> MatAsset(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	auto MakePart = [&](const TCHAR* Name, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, const FLinearColor& Color) -> UMaterialInstanceDynamic*
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetStaticMesh(Mesh);
		C->SetRelativeLocation(Loc);
		C->SetRelativeScale3D(Scale);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetupAttachment(Root);
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(MatAsset.Object, this);
		D->SetVectorParameterValue(FName("Color"), Color);
		C->SetMaterial(0, D);
		return D;
	};

	// 沉稳写实原厂汽车车漆色卡（彻底告别刺眼荧光绿与玩具色）
	static const FLinearColor BodyColors[] =
	{
		FLinearColor(0.86f, 0.87f, 0.89f), // 珍珠白
		FLinearColor(0.08f, 0.09f, 0.11f), // 曜石黑
		FLinearColor(0.56f, 0.59f, 0.63f), // 星光银
		FLinearColor(0.46f, 0.09f, 0.10f), // 酒红色
		FLinearColor(0.09f, 0.21f, 0.38f), // 深海蓝
		FLinearColor(0.58f, 0.50f, 0.39f), // 香槟金
		FLinearColor(0.28f, 0.30f, 0.34f), // 钛金灰
		FLinearColor(0.11f, 0.26f, 0.22f)  // 墨青绿
	};
	const int32 Seed = static_cast<int32>(GetTypeHash(GetName()) % 8u);
	const int32 ModelType = (Seed % 4); // 0: 轿车, 1: 城市SUV, 2: 商务MPV, 3: 动感轿跑

	UStaticMesh* BodyMesh = KeMuSanAssets::TrafficSedanBody();
	if (ModelType == 1) { BodyMesh = KeMuSanAssets::TrafficSUVBody(); }
	else if (ModelType == 2) { BodyMesh = KeMuSanAssets::TrafficVanBody(); }
	else if (ModelType == 3 && KeMuSanAssets::TrafficCoupeBody()) { BodyMesh = KeMuSanAssets::TrafficCoupeBody(); }
	UStaticMesh* SedanWheelMesh = KeMuSanAssets::WheelSedan();
	UMaterialInterface* PaintBase = KeMuSanAssets::MatCarPaint();

	if (BodyMesh)
	{
		UStaticMeshComponent* BodyComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
		BodyComp->SetStaticMesh(BodyMesh);
		BodyComp->SetRelativeLocation(FVector::ZeroVector);
		BodyComp->SetRelativeScale3D(FVector::OneVector);
		BodyComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BodyComp->ComponentTags.Add(TEXT("DeformableBody"));
		BodyComp->SetupAttachment(Root);

		// 按材质槽名覆盖金属漆颜色（保留玻璃、黑饰条、镀铬、灯具各自 PBR 材质）
		const int32 NumSlots = BodyMesh->GetStaticMaterials().Num();
		for (int32 SlotIdx = 0; SlotIdx < NumSlots; ++SlotIdx)
		{
			const FName SlotName = BodyMesh->GetStaticMaterials()[SlotIdx].MaterialSlotName;
			const FString Lower = SlotName.ToString().ToLower();
			if (SlotIdx == 0 || Lower.Contains(TEXT("carpaint")) || Lower.Contains(TEXT("body")) || Lower.Contains(TEXT("paint")))
			{
				UMaterialInstanceDynamic* Dyn = UMaterialInstanceDynamic::Create(PaintBase, this);
				Dyn->SetVectorParameterValue(FName("Color"), BodyColors[Seed]);
				BodyComp->SetMaterial(SlotIdx, Dyn);
			}
		}
		Body = BodyComp;
	}
	else
	{
		FVector BodyScale(4.2f, 1.8f, 1.0f);
		FVector CabinLoc(-15.f, 0.f, 152.f);
		FVector CabinScale(2.2f, 1.68f, 0.62f);
		if (ModelType == 1) { BodyScale = FVector(4.4f, 1.88f, 1.15f); CabinLoc = FVector(-10.f, 0.f, 158.f); CabinScale = FVector(2.6f, 1.72f, 0.70f); }
		else if (ModelType == 2) { BodyScale = FVector(4.5f, 1.82f, 1.25f); CabinLoc = FVector(5.f, 0.f, 165.f); CabinScale = FVector(3.2f, 1.70f, 0.85f); }
		MakePart(TEXT("Body"), CubeAsset.Object, FVector(0.f, 0.f, 72.f), BodyScale, BodyColors[Seed]);
		MakePart(TEXT("Cabin"), CubeAsset.Object, CabinLoc, CabinScale, FLinearColor(0.10f, 0.13f, 0.17f));
		MakePart(TEXT("HeadL"), CubeAsset.Object, FVector(211.f, 60.f, 72.f), FVector(0.10f, 0.30f, 0.16f), FLinearColor(0.95f, 0.95f, 0.85f));
		MakePart(TEXT("HeadR"), CubeAsset.Object, FVector(211.f, -60.f, 72.f), FVector(0.10f, 0.30f, 0.16f), FLinearColor(0.95f, 0.95f, 0.85f));
		MakePart(TEXT("TailL"), CubeAsset.Object, FVector(-211.f, 60.f, 72.f), FVector(0.10f, 0.30f, 0.14f), FLinearColor(0.6f, 0.04f, 0.03f));
		MakePart(TEXT("TailR"), CubeAsset.Object, FVector(-211.f, -60.f, 72.f), FVector(0.10f, 0.30f, 0.14f), FLinearColor(0.6f, 0.04f, 0.03f));
	}

	auto MakeWheel = [&](const TCHAR* Name, const FVector& Loc, bool bRightSide)
	{
		UStaticMeshComponent* W = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		if (SedanWheelMesh)
		{
			W->SetStaticMesh(SedanWheelMesh);
			W->SetRelativeLocation(Loc);
			W->SetRelativeRotation(FRotator(0.f, bRightSide ? 180.f : 0.f, 0.f));
			W->SetRelativeScale3D(FVector::OneVector);
		}
		else
		{
			W->SetStaticMesh(CylAsset.Object);
			W->SetRelativeLocation(Loc);
			W->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
			W->SetRelativeScale3D(FVector(0.65f, 0.65f, 0.22f));
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(MatAsset.Object, this);
			D->SetVectorParameterValue(FName("Color"), FLinearColor(0.06f, 0.06f, 0.07f));
			W->SetMaterial(0, D);
		}
		W->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		W->ComponentTags.Add(TEXT("WheelVisual"));
		W->SetupAttachment(Root);
	};
	const float WTrackY = (ModelType == 3) ? 90.f : 86.f;
	MakeWheel(TEXT("WheelFL"), FVector(ModelType == 1 ? 136.f : (ModelType == 2 ? 144.f : (ModelType == 3 ? 120.f : 134.f)), -WTrackY, 32.5f), false);
	MakeWheel(TEXT("WheelFR"), FVector(ModelType == 1 ? 136.f : (ModelType == 2 ? 144.f : (ModelType == 3 ? 120.f : 134.f)), WTrackY, 32.5f), true);
	MakeWheel(TEXT("WheelRL"), FVector(ModelType == 1 ? -132.f : (ModelType == 2 ? -142.f : (ModelType == 3 ? -144.f : -124.f)), -WTrackY, 32.5f), false);
	MakeWheel(TEXT("WheelRR"), FVector(ModelType == 1 ? -132.f : (ModelType == 2 ? -142.f : (ModelType == 3 ? -144.f : -124.f)), WTrackY, 32.5f), true);
}

void AAICar::InitRoute(const FVector& InStart,const FVector& InEnd,float InSpeedKmh)
{
 Activate(InSpeedKmh);
 const FVector Direction=(InEnd-InStart).GetSafeNormal();
 SetPose(InStart,FMath::RadiansToDegrees(FMath::Atan2(Direction.Y,Direction.X)));
 EndLoc=InEnd*100.f;StartLoc=InStart*100.f;
 TargetPosition=EndLoc;bRouteMode=true;
}

void AAICar::Tick(float Dt)
{
 Super::Tick(Dt);
 if(!bActive||!PhysicsBody->IsSimulatingPhysics())return;
 const FVector Forward=GetActorForwardVector();
 const float Speed=FVector::DotProduct(PhysicsBody->GetPhysicsLinearVelocity(),Forward)*.01f;
 const float Error=FMath::FindDeltaAngleDegrees(GetActorRotation().Yaw,TargetYaw);
 const FVector Delta=TargetPosition-GetActorLocation();
 const float Correction=SpeedMs>.01f?FMath::Clamp(FVector::DotProduct(Delta,Forward)*.01f,-2.f,2.f):0.f;
 const float Accel=FMath::Clamp((SpeedMs+Correction-Speed)*2.f,-8.f,2.f);
 const bool Recovering=GetWorld()->GetTimeSeconds()-LastHitTime<1.f;
 VehiclePhysics::Drive(PhysicsBody,Recovering?0.f:Accel,Recovering?PhysicsBody->GetPhysicsAngularVelocityInRadians().Z:FMath::DegreesToRadians(Error)*2.f,Dt,!Recovering,Recovering?0.f:FMath::Clamp(FVector::DotProduct(Delta,GetActorRightVector())*.02f,-1.5f,1.5f));
 if(bRouteMode && FVector::Dist2D(GetActorLocation(),EndLoc)<250.f)Deactivate();
}

void AAICar::Activate(float InSpeedKmh)
{
 Damage->Repair();
 if (Vfx) { Vfx->ClearAllVfx(); }
 VehicleContacts=0;
 bNeedsTeleport=true;
 LastHitTime=-1000.f;
	bActive = true;
	bRouteMode = false;
	SpeedMs = InSpeedKmh / 3.6f;
	SetActorHiddenInGame(false);
}

void AAICar::Deactivate()
{
 if (Vfx) { Vfx->ClearAllVfx(); }
 Dynamics->SetCollisionActive(false);
 PhysicsBody->SetSimulatePhysics(false);
 PhysicsBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	bActive = false;
	bRouteMode = false;
	SetActorHiddenInGame(true);
}

void AAICar::SetPose(const FVector& Pos,float Yaw)
{
 TargetPosition=Pos*100.f+FVector(0,0,Dynamics->RideHeightCm);TargetYaw=Yaw;
 if(bNeedsTeleport)
 {
  SetActorLocationAndRotation(TargetPosition,FRotator(0,Yaw,0),false,nullptr,ETeleportType::TeleportPhysics);
  PhysicsBody->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
  PhysicsBody->SetSimulatePhysics(true);
  Dynamics->SetCollisionActive(true);
  PhysicsBody->SetPhysicsLinearVelocity(FVector::ZeroVector);
  PhysicsBody->SetPhysicsAngularVelocityInRadians(FVector::ZeroVector);
  bNeedsTeleport=false;
 }
}

void AAICar::OnVehicleHit(UPrimitiveComponent*,AActor*,UPrimitiveComponent* Other,FVector Impulse,const FHitResult& Hit)
{
 Damage->Impact(Hit,Impulse,PhysicsBody->GetMass());
 if(Other&&Other->GetCollisionObjectType()==ECC_Vehicle&&Impulse.Size()>100.f){LastHitTime=GetWorld()->GetTimeSeconds();++VehicleContacts;}
}

void AAICar::MakeHeavyTruck()
{
	Damage->RebuildPanels();
	TArray<UProceduralMeshComponent*> OldPanels;
	GetComponents(OldPanels);
	for (UProceduralMeshComponent* Panel : OldPanels)
	{
		Panel->SetVisibility(false);
	}
	bHeavyTruck = true;
	Tags.AddUnique(TEXT("HeavyTruck"));
	Dynamics->SetHeavyTruck();

	TArray<UStaticMeshComponent*> OldParts;
	GetComponents(OldParts);
	for (UStaticMeshComponent* Part : OldParts)
	{
		Part->SetVisibility(false);
	}

	UStaticMesh* CabMesh = KeMuSanAssets::HeavyTruckCab();
	UStaticMesh* CargoMesh = KeMuSanAssets::HeavyTruckCargo();
	UStaticMesh* TruckWheelMesh = KeMuSanAssets::WheelTruck();
	const float RideH = Dynamics->RideHeightCm;

	if (CabMesh && CargoMesh && TruckWheelMesh)
	{
		auto AttachTruckMesh = [&](UStaticMesh* Mesh, const FVector& Loc, const FRotator& Rot, FName Tag)
		{
			UStaticMeshComponent* Comp = NewObject<UStaticMeshComponent>(this);
			Comp->SetStaticMesh(Mesh);
			Comp->SetupAttachment(PhysicsBody);
			Comp->SetRelativeLocation(Loc - FVector(0.f, 0.f, RideH));
			Comp->SetRelativeRotation(Rot);
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->ComponentTags.Add(Tag);
			Comp->RegisterComponent();
			return Comp;
		};

		UStaticMeshComponent* CabComp = AttachTruckMesh(CabMesh, FVector::ZeroVector, FRotator::ZeroRotator, TEXT("DeformableBody"));
		if (UMaterialInstanceDynamic* CabMat = UMaterialInstanceDynamic::Create(KeMuSanAssets::MatCarPaint(), this))
		{
			CabMat->SetVectorParameterValue(FName("Color"), FLinearColor(0.10f, 0.30f, 0.62f));
			CabComp->SetMaterial(0, CabMat);
		}
		UStaticMeshComponent* CargoComp = AttachTruckMesh(CargoMesh, FVector::ZeroVector, FRotator::ZeroRotator, TEXT("DeformableBody"));
		if (UMaterialInstanceDynamic* CargoMat = UMaterialInstanceDynamic::Create(KeMuSanAssets::MatMatte(), this))
		{
			CargoMat->SetVectorParameterValue(FName("Color"), FLinearColor(0.72f, 0.34f, 0.12f));
			CargoComp->SetMaterial(0, CargoMat);
		}
		for (float X : { 320.f, -180.f, -325.f })
		{
			for (float Y : { -118.f, 118.f })
			{
				AttachTruckMesh(TruckWheelMesh, FVector(X, Y, 44.f), FRotator(0.f, Y > 0.f ? 180.f : 0.f, 0.f), TEXT("WheelVisual"));
			}
		}
	}
	else
	{
		UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
		UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
		UMaterial* Material = LoadObject<UMaterial>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
		auto Part = [&](const FVector& Position, const FVector& Scale, FLinearColor Color, bool bWheel = false)
		{
			UStaticMeshComponent* Mesh = NewObject<UStaticMeshComponent>(this);
			Mesh->SetStaticMesh(bWheel ? Cylinder : Cube);
			Mesh->SetupAttachment(PhysicsBody);
			Mesh->SetRelativeLocation(Position - FVector(0.f, 0.f, RideH));
			Mesh->SetRelativeScale3D(Scale);
			if (bWheel) { Mesh->SetRelativeRotation(FRotator(0.f, 0.f, 90.f)); }
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->RegisterComponent();
			UMaterialInstanceDynamic* Dyn = UMaterialInstanceDynamic::Create(Material, this);
			Dyn->SetVectorParameterValue(TEXT("Color"), Color);
			Mesh->SetMaterial(0, Dyn);
		};
		Part(FVector(0, 0, 75), FVector(8.8, 2.3, 0.3), FLinearColor(0.08, 0.09, 0.1));
		Part(FVector(325, 0, 150), FVector(2.4, 2.4, 2.3), FLinearColor(0.12, 0.3, 0.65));
		Part(FVector(447, 0, 195), FVector(0.04, 2.05, 0.7), FLinearColor(0.03, 0.06, 0.09));
		Part(FVector(-115, 0, 185), FVector(6.3, 2.45, 2.1), FLinearColor(0.65, 0.31, 0.12));
		Part(FVector(450, 0, 95), FVector(0.1, 2.2, 0.2), FLinearColor(0.7, 0.72, 0.75));
		for (float X : { 320.f, -180.f, -325.f })
		{
			for (float Y : { -118.f, 118.f })
			{
				Part(FVector(X, Y, 44), FVector(0.88, 0.88, 0.28), FLinearColor(0.04, 0.04, 0.05), true);
			}
		}
	}

	VehiclePhysics::Configure(PhysicsBody, FVector(450.f, 125.f, 120.f), 14000.f);
	Damage->RebuildPanels();
	Dynamics->InvalidateWheelCache();
	if (!bActive)
	{
		PhysicsBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanPhysics] heavy_truck mass=14000 length=9 width=2.5 name=%s"), *GetName());
}

// ---------------------------------------------------------------------------
// APedestrian
// ---------------------------------------------------------------------------
APedestrian::APedestrian()
{
	// 由 TrafficManager 按规则统一驱动，避免等待/放行状态被重复 Tick。
	PrimaryActorTick.bCanEverTick = false;
	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UMaterial> MatAsset(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	auto MakePart = [&](const TCHAR* Name, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, const FLinearColor& Color) -> UStaticMeshComponent*
	{
		UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		C->SetStaticMesh(Mesh);
		C->SetRelativeLocation(Loc);
		C->SetRelativeScale3D(Scale);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetupAttachment(Root);
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(MatAsset.Object, this);
		D->SetVectorParameterValue(FName("Color"), Color);
		C->SetMaterial(0, D);
		return C;
	};

	UStaticMesh* TorsoMesh = KeMuSanAssets::PedTorso();
	UStaticMesh* HeadMesh = KeMuSanAssets::PedHead();
	UStaticMesh* ArmMesh = KeMuSanAssets::PedArm();
	UStaticMesh* LegMesh = KeMuSanAssets::PedLeg();
	UStaticMesh* UmbMesh = KeMuSanAssets::PedUmbrella();

	static const FLinearColor ShirtPalette[] = {
		FLinearColor(0.84f, 0.30f, 0.22f), FLinearColor(0.18f, 0.42f, 0.72f),
		FLinearColor(0.22f, 0.56f, 0.36f), FLinearColor(0.86f, 0.68f, 0.18f),
		FLinearColor(0.48f, 0.30f, 0.64f), FLinearColor(0.25f, 0.28f, 0.32f),
		FLinearColor(0.88f, 0.52f, 0.24f), FLinearColor(0.76f, 0.78f, 0.80f),
	};
	static const FLinearColor PantsPalette[] = {
		FLinearColor(0.14f, 0.20f, 0.34f), FLinearColor(0.20f, 0.21f, 0.24f),
		FLinearColor(0.32f, 0.28f, 0.22f), FLinearColor(0.18f, 0.26f, 0.28f),
	};
	static const FLinearColor UmbPalette[] = {
		FLinearColor(0.16f, 0.48f, 0.82f), FLinearColor(0.86f, 0.24f, 0.22f),
		FLinearColor(0.92f, 0.76f, 0.16f), FLinearColor(0.20f, 0.62f, 0.44f),
	};
	const uint32 Seed = GetTypeHash(GetName());
	const FLinearColor ShirtCol = ShirtPalette[Seed % 8];
	const FLinearColor PantsCol = PantsPalette[(Seed / 3) % 4];
	const FLinearColor UmbCol = UmbPalette[(Seed / 5) % 4];

	USkeletalMesh* PedSkelMesh = (Seed % 2 == 0) ? KeMuSanAssets::PedestrianMeshMale() : KeMuSanAssets::PedestrianMeshFemale();
	if (PedSkelMesh)
	{
		bUseSkeletal = true;
		SkelMesh = CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("PedSkeletal"));
		SkelMesh->SetSkeletalMesh(PedSkelMesh);
		// UE Mannequin 默认朝 +Y，旋转 -90° 对齐 Actor 前向 +X，脚底贴地 Z=0
		SkelMesh->SetRelativeLocation(FVector(0.f, 0.f, 0.f));
		SkelMesh->SetRelativeRotation(FRotator(0.f, -90.f, 0.f));
		SkelMesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
		SkelMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		SkelMesh->SetCastShadow(true);
		SkelMesh->SetupAttachment(Root);

		// 为写实骨骼行人叠加自然日常色调区分（兼容 UE5 Manny/Quinn Tint 参数）
		static const FLinearColor SuitTints[] = {
			FLinearColor(0.20f, 0.28f, 0.42f), FLinearColor(0.32f, 0.34f, 0.36f),
			FLinearColor(0.46f, 0.38f, 0.30f), FLinearColor(0.44f, 0.22f, 0.22f),
			FLinearColor(0.22f, 0.36f, 0.28f), FLinearColor(0.68f, 0.66f, 0.62f),
		};
		const FLinearColor Suit = SuitTints[Seed % 6];
		for (int32 mi = 0; mi < SkelMesh->GetNumMaterials(); ++mi)
		{
			if (UMaterialInstanceDynamic* MID = SkelMesh->CreateAndSetMaterialInstanceDynamic(mi))
			{
				MID->SetVectorParameterValue(FName("Tint"), Suit);
				MID->SetVectorParameterValue(FName("BodyColor"), Suit);
				MID->SetVectorParameterValue(FName("PrimaryColor"), Suit);
			}
		}

		if (UmbMesh)
		{
			UmbrellaComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Umbrella"));
			UmbrellaComp->SetStaticMesh(UmbMesh);
			UmbrellaComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			UmbrellaComp->SetupAttachment(Root);
			UmbrellaComp->SetRelativeLocation(FVector(12.f, 22.f, 128.f));
			UmbrellaComp->SetRelativeRotation(FRotator(6.f, 0.f, -8.f));
			if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(KeMuSanAssets::MatMatte(), this))
			{
				M->SetVectorParameterValue(FName("Color"), UmbCol);
				UmbrellaComp->SetMaterial(0, M);
			}
			UmbrellaComp->SetVisibility(false);
		}
	}
	else if (TorsoMesh && HeadMesh && ArmMesh && LegMesh)
	{
		bArticulated = true;
		UMaterialInterface* MatteBase = KeMuSanAssets::MatMatte();

		BodyComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Torso"));
		BodyComp->SetStaticMesh(TorsoMesh);
		BodyComp->SetRelativeLocation(FVector(0.f, 0.f, 84.f));
		BodyComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BodyComp->SetupAttachment(Root);
		if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(MatteBase, this))
		{
			M->SetVectorParameterValue(FName("Color"), ShirtCol);
			BodyComp->SetMaterial(0, M);
		}

		HeadComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Head"));
		HeadComp->SetStaticMesh(HeadMesh);
		HeadComp->SetRelativeLocation(FVector(0.f, 0.f, 55.f));
		HeadComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		HeadComp->SetupAttachment(BodyComp);

		auto MakeLimb = [&](const TCHAR* Name, UStaticMesh* Mesh, USceneComponent* Parent, const FVector& RelLoc, const FLinearColor& Col) -> UStaticMeshComponent*
		{
			UStaticMeshComponent* C = CreateDefaultSubobject<UStaticMeshComponent>(Name);
			C->SetStaticMesh(Mesh);
			C->SetRelativeLocation(RelLoc);
			C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			C->SetupAttachment(Parent);
			if (UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(MatteBase, this))
			{
				M->SetVectorParameterValue(FName("Color"), Col);
				C->SetMaterial(0, M);
			}
			return C;
		};
		ArmLComp = MakeLimb(TEXT("ArmL"), ArmMesh, BodyComp, FVector(0.f, -24.f, 48.f), ShirtCol);
		ArmRComp = MakeLimb(TEXT("ArmR"), ArmMesh, BodyComp, FVector(0.f, 24.f, 48.f), ShirtCol);
		LegLComp = MakeLimb(TEXT("LegL"), LegMesh, Root, FVector(0.f, -10.f, 84.f), PantsCol);
		LegRComp = MakeLimb(TEXT("LegR"), LegMesh, Root, FVector(0.f, 10.f, 84.f), PantsCol);

		if (UmbMesh)
		{
			UmbrellaComp = MakeLimb(TEXT("Umbrella"), UmbMesh, BodyComp, FVector(4.f, 10.f, 48.f), UmbCol);
			UmbrellaComp->SetRelativeRotation(FRotator(0.f, 0.f, -8.f));
			UmbrellaComp->SetVisibility(false);
		}
	}
	else if (UStaticMesh* PedMesh = KeMuSanAssets::Pedestrian())
	{
		BodyComp = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
		BodyComp->SetStaticMesh(PedMesh);
		BodyComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		BodyComp->SetupAttachment(Root);
		HeadComp = BodyComp;
	}
	else
	{
		BodyComp = MakePart(TEXT("Body"), CubeAsset.Object, FVector(0.f, 0.f, 105.f), FVector(0.42f, 0.30f, 0.8f), FLinearColor(0.85f, 0.3f, 0.18f));
		HeadComp = MakePart(TEXT("Head"), CubeAsset.Object, FVector(0.f, 0.f, 162.f), FVector(0.32f, 0.32f, 0.32f), FLinearColor(0.95f, 0.8f, 0.65f));
		MakePart(TEXT("LegL"), CubeAsset.Object, FVector(0.f, 12.f, 36.f), FVector(0.14f, 0.14f, 0.72f), FLinearColor(0.15f, 0.18f, 0.3f));
		MakePart(TEXT("LegR"), CubeAsset.Object, FVector(0.f, -12.f, 36.f), FVector(0.14f, 0.14f, 0.72f), FLinearColor(0.15f, 0.18f, 0.3f));
	}

	// 5 枚微型 3D 发光生物力学传感节点（默认隐藏，全部 NoCollision）
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereAsset(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	UMaterialInterface* LampBase = KeMuSanAssets::MatEmissiveLamp();
	static const FName BoneNames[5] = {
		TEXT("head"), TEXT("spine_03"), TEXT("pelvis"), TEXT("calf_l"), TEXT("calf_r")
	};
	static const FVector FallbackLocs[5] = {
		FVector(0.f, 0.f, 162.f), FVector(0.f, 0.f, 128.f), FVector(0.f, 0.f, 92.f),
		FVector(0.f, -10.f, 44.f), FVector(0.f, 10.f, 44.f)
	};
	if (SphereAsset.Succeeded() && (LampBase || MatAsset.Succeeded()))
	{
		for (int32 i = 0; i < 5; ++i)
		{
			UStaticMeshComponent* Node = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("PedSensor_%d"), i));
			Node->SetStaticMesh(SphereAsset.Object);
			Node->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Node->SetCastShadow(false);
			Node->SetRelativeScale3D(FVector(0.11f));
			if (bUseSkeletal && SkelMesh && SkelMesh->DoesSocketExist(BoneNames[i]))
			{
				Node->SetupAttachment(SkelMesh, BoneNames[i]);
				Node->SetRelativeLocation(FVector::ZeroVector);
			}
			else if (bUseSkeletal && SkelMesh)
			{
				Node->SetupAttachment(Root);
				Node->SetRelativeLocation(FallbackLocs[i]);
			}
			else
			{
				Node->SetupAttachment(Root);
				Node->SetRelativeLocation(FallbackLocs[i]);
			}
			UMaterialInstanceDynamic* M = UMaterialInstanceDynamic::Create(LampBase ? LampBase : static_cast<UMaterialInterface*>(MatAsset.Object), this);
			M->SetVectorParameterValue(FName("Color"), FLinearColor(0.22f, 0.90f, 0.42f));
			M->SetScalarParameterValue(FName("EmissiveBoost"), 3.2f);
			Node->SetMaterial(0, M);
			Node->SetVisibility(false);
			PedSensorNodes[i] = Node;
			PedSensorMats[i] = M;
		}
	}
}

void APedestrian::PrepareCrossing(const FVector& InFrom, const FVector& InTo, float InSpeedMs)
{
	From = InFrom;
	To = InTo;
	Speed = FMath::Max(0.2f, InSpeedMs);
	TotalDist = FMath::Max(1.f, FVector::Dist(From, To));
	Traveled = 0.f;
	bQueued = true;
	bWaiting = true;
	bActive = false;
	bImpactFallen = false;
	ImpactFallRot = FRotator::ZeroRotator;
	if (SkelMesh) { SkelMesh->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator(0.f, -90.f, 0.f)); }
	SetActorLocation(From * 100.f);
	SetActorRotation((To - From).Rotation());
	SetActorHiddenInGame(false);
	UpdateSensorVisuals(false, 0, 0, 0, 0, 0);
	if (bUseSkeletal && SkelMesh)
	{
		if (UAnimSequence* IdleAnim = KeMuSanAssets::PedestrianAnimIdle())
		{
			SkelMesh->PlayAnimation(IdleAnim, true);
			SkelMesh->SetPlayRate(1.0f);
		}
		bPlayingWalkAnim = false;
	}
}

void APedestrian::ReleaseCrossing()
{
	if (!bQueued)
	{
		return;
	}
	bWaiting = false;
	bActive = true;
	SetActorHiddenInGame(false);
	if (bUseSkeletal && SkelMesh)
	{
		if (UAnimSequence* WalkAnim = KeMuSanAssets::PedestrianAnimWalk())
		{
			SkelMesh->PlayAnimation(WalkAnim, true);
			SkelMesh->SetPlayRate(FMath::Clamp(Speed / 1.45f, 0.7f, 1.45f));
		}
		bPlayingWalkAnim = true;
	}
}

void APedestrian::StartCrossing(const FVector& InFrom, const FVector& InTo, float InSpeedMs)
{
	PrepareCrossing(InFrom, InTo, InSpeedMs);
	ReleaseCrossing();
}

void APedestrian::StopCrossing()
{
	bActive = false;
	bQueued = false;
	bWaiting = false;
	bImpactFallen = false;
	ImpactFallRot = FRotator::ZeroRotator;
	if (SkelMesh) { SkelMesh->SetRelativeLocationAndRotation(FVector::ZeroVector, FRotator(0.f, -90.f, 0.f)); }
	Traveled = 0.f;
	SetActorHiddenInGame(true);
	UpdateSensorVisuals(false, 0, 0, 0, 0, 0);
}

void APedestrian::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bQueued)
	{
		return;
	}

	// 雨天自动撑起雨伞
	const bool bRain = AWeatherManager::Get(GetWorld()) && AWeatherManager::Get(GetWorld())->GetWeather() == EWeatherType::Rainy;
	if (UmbrellaComp)
	{
		UmbrellaComp->SetVisibility(bRain);
	}

	if (bWaiting)
	{
		// 等待时站直（骨骼动画循环 Idle，分体回退左右观望）
		const float Now = GetWorld()->GetTimeSeconds();
		if (bUseSkeletal && SkelMesh)
		{
			if (bPlayingWalkAnim)
			{
				if (UAnimSequence* IdleAnim = KeMuSanAssets::PedestrianAnimIdle())
				{
					SkelMesh->PlayAnimation(IdleAnim, true);
					SkelMesh->SetPlayRate(1.0f);
				}
				bPlayingWalkAnim = false;
			}
			if (UmbrellaComp) { UmbrellaComp->SetRelativeRotation(FRotator(6.f, 0.f, -8.f)); }
		}
		else if (bArticulated)
		{
			BodyComp->SetRelativeLocation(FVector(0.f, 0.f, 84.f));
			BodyComp->SetRelativeRotation(FRotator(0.f, 0.f, FMath::Sin(Now * 1.5f) * 1.2f));
			HeadComp->SetRelativeRotation(FRotator(0.f, FMath::Sin(Now * 1.4f) * 28.f, 0.f));
			LegLComp->SetRelativeRotation(FRotator::ZeroRotator);
			LegRComp->SetRelativeRotation(FRotator::ZeroRotator);
			ArmLComp->SetRelativeRotation(FRotator(0.f, 0.f, 0.f));
			ArmRComp->SetRelativeRotation(FRotator(bRain ? 38.f : 0.f, 0.f, 0.f));
			if (UmbrellaComp) { UmbrellaComp->SetRelativeRotation(FRotator(0.f, 0.f, -8.f)); }
		}
		else
		{
			const float Sway = FMath::Sin(Now * 2.0f) * 1.5f;
			BodyComp->SetRelativeRotation(FRotator(Sway, 0.f, 0.f));
		}
		return;
	}

	if (!bActive)
	{
		return;
	}

	if (bImpactFallen)
	{
		if (SkelMesh)
		{
			SkelMesh->SetRelativeLocation(FVector(0.f, 0.f, 18.f));
			SkelMesh->SetRelativeRotation(ImpactFallRot);
		}
		else if (BodyComp)
		{
			BodyComp->SetRelativeRotation(FRotator(80.f, 0.f, 0.f));
		}
		return;
	}

	const FVector Dir = (To - From).GetSafeNormal();
	Traveled += Speed * DeltaSeconds;
	SetActorLocation((From + Dir * FMath::Min(Traveled, TotalDist)) * 100.f);

	// 拟真步态：骨骼模型直接由 UE 动捕 Walk 动画驱动（按速度同步步频零滑步）
	if (bUseSkeletal && SkelMesh)
	{
		if (!bPlayingWalkAnim)
		{
			if (UAnimSequence* WalkAnim = KeMuSanAssets::PedestrianAnimWalk())
			{
				SkelMesh->PlayAnimation(WalkAnim, true);
			}
			bPlayingWalkAnim = true;
		}
		SkelMesh->SetPlayRate(FMath::Clamp(Speed / 1.45f, 0.7f, 1.45f));
		if (UmbrellaComp)
		{
			const float BobCm = FMath::Abs(FMath::Sin(Traveled * 4.4f)) * 2.5f;
			UmbrellaComp->SetRelativeLocation(FVector(12.f, 22.f, 128.f + BobCm));
		}
	}
	else if (bArticulated)
	{
		const float Phase = Traveled * 4.4f;
		const float LegSwing = FMath::Sin(Phase) * 32.f;
		const float ArmSwing = -FMath::Sin(Phase) * 26.f;
		const float BobCm = FMath::Abs(FMath::Sin(Phase)) * 3.5f;
		BodyComp->SetRelativeLocation(FVector(0.f, 0.f, 84.f + BobCm));
		BodyComp->SetRelativeRotation(FRotator(3.f, 0.f, FMath::Sin(Phase) * 2.0f));
		HeadComp->SetRelativeRotation(FRotator(-2.f, FMath::Sin(Phase * 0.5f) * 6.f, 0.f));
		LegLComp->SetRelativeRotation(FRotator(LegSwing, 0.f, 0.f));
		LegRComp->SetRelativeRotation(FRotator(-LegSwing, 0.f, 0.f));
		ArmLComp->SetRelativeRotation(FRotator(ArmSwing, 0.f, 0.f));
		ArmRComp->SetRelativeRotation(FRotator(bRain ? 38.f : -ArmSwing, 0.f, 0.f));
		if (UmbrellaComp) { UmbrellaComp->SetRelativeRotation(FRotator(0.f, 0.f, -8.f)); }
	}
	else
	{
		const float Swing = FMath::Sin(Traveled * 4.5f) * 4.f;
		BodyComp->SetRelativeRotation(FRotator(Swing, 0.f, 0.f));
	}

	if (Traveled >= TotalDist)
	{
		bActive = false;
		bQueued = false;
		bWaiting = false;
		SetActorHiddenInGame(true);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] pedestrian_complete"));
	}
}

bool APedestrian::IsOnRoad(float CrosswalkXLocal, float RoadHalfWidth) const
{
	if (!bActive)
	{
		return false;
	}
	const FVector L = GetActorLocation() * 0.01f;
	return FMath::Abs(L.X - CrosswalkXLocal) < 7.f && FMath::Abs(L.Y) < RoadHalfWidth + 1.f;
}

void APedestrian::UpdateSensorVisuals(bool bShowSensors, int32 MaxAIS, int32 HeadAIS, int32 ChestAIS, int32 PelvisAIS, int32 LegAIS)
{
	const int32 AisArr[5] = { HeadAIS, ChestAIS, PelvisAIS, LegAIS, LegAIS };
	const float Pulse = GetWorld() ? (0.5f + 0.5f * FMath::Sin(GetWorld()->GetTimeSeconds() * 14.f)) : 1.f;
	auto AisColor = [](int32 A) -> FLinearColor
	{
		switch (A)
		{
		case 0:  return FLinearColor(0.22f, 0.90f, 0.42f);
		case 1:  return FLinearColor(0.98f, 0.86f, 0.20f);
		case 2:  return FLinearColor(1.00f, 0.56f, 0.14f);
		case 3:  return FLinearColor(0.98f, 0.24f, 0.20f);
		default: return FLinearColor(0.84f, 0.14f, 0.52f);
		}
	};

	for (int32 i = 0; i < 5; ++i)
	{
		if (!PedSensorNodes[i]) { continue; }
		PedSensorNodes[i]->SetVisibility(bShowSensors && !IsHidden());
		if (bShowSensors && PedSensorMats[i])
		{
			const int32 A = AisArr[i];
			const float Boost = (A >= 3) ? (3.5f + 5.5f * Pulse) : (A >= 1 ? 4.5f : 2.8f);
			PedSensorMats[i]->SetVectorParameterValue(FName("Color"), AisColor(A));
			PedSensorMats[i]->SetScalarParameterValue(FName("EmissiveBoost"), Boost);
			const float Scale = (A >= 3 || (bImpactFallen && MaxAIS >= 2)) ? 0.17f : 0.12f;
			PedSensorNodes[i]->SetRelativeScale3D(FVector(Scale));
		}
	}
}

void APedestrian::TriggerImpactReaction(const FVector& HitDir)
{
	if (!bActive && !bQueued) { return; }
	bImpactFallen = true;
	const FVector LocalDir = GetActorTransform().InverseTransformVectorNoScale(HitDir.GetSafeNormal2D());
	const float RollSign = (LocalDir.Y >= 0.f) ? 1.f : -1.f;
	ImpactFallRot = FRotator(78.f, -90.f, RollSign * 14.f);
	if (SkelMesh)
	{
		SkelMesh->SetRelativeLocation(FVector(0.f, 0.f, 18.f));
		SkelMesh->SetRelativeRotation(ImpactFallRot);
		if (UAnimSequence* IdleAnim = KeMuSanAssets::PedestrianAnimIdle())
		{
			SkelMesh->PlayAnimation(IdleAnim, false);
		}
	}
}

FVector APedestrian::GetSensorWorldLocation(int32 Index) const
{
	if (Index >= 0 && Index < 5 && PedSensorNodes[Index])
	{
		return PedSensorNodes[Index]->GetComponentLocation();
	}
	return GetActorLocation();
}

// ---------------------------------------------------------------------------
// ATrafficLight
// ---------------------------------------------------------------------------
ATrafficLight::ATrafficLight()
{
	PrimaryActorTick.bCanEverTick = true;
	SetActorEnableCollision(false);

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterial> MatAsset(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	Pole = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Pole"));
	Pole->SetStaticMesh(CylAsset.Object);
	Pole->SetRelativeLocation(FVector(0.f, 0.f, 260.f));
	Pole->SetRelativeScale3D(FVector(0.12f, 0.12f, 2.6f));
	Pole->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Pole->SetupAttachment(Root);
	UMaterialInstanceDynamic* PoleMat = UMaterialInstanceDynamic::Create(MatAsset.Object, this);
	PoleMat->SetVectorParameterValue(FName("Color"), FLinearColor(0.35f, 0.35f, 0.37f));
	Pole->SetMaterial(0, PoleMat);

	auto MakeHead = [&](const TCHAR* Name, float Height, UStaticMeshComponent*& OutComp, UMaterialInstanceDynamic*& OutMat)
	{
		OutComp = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		OutComp->SetStaticMesh(CubeAsset.Object);
		OutComp->SetRelativeLocation(FVector(0.f, 0.f, Height));
		OutComp->SetRelativeScale3D(FVector(0.5f, 0.5f, 0.5f));
		OutComp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		OutComp->SetupAttachment(Root);
		OutMat = UMaterialInstanceDynamic::Create(KeMuSanAssets::MatEmissiveLamp(), this);
		OutMat->SetScalarParameterValue(FName("EmissiveBoost"), 0.0f);
		OutComp->SetMaterial(0, OutMat);
	};

	// 上红 中黄 下绿
	MakeHead(TEXT("HeadRed"), 550.f, HeadRed, RedMat);
	MakeHead(TEXT("HeadYellow"), 490.f, HeadYellow, YellowMat);
	MakeHead(TEXT("HeadGreen"), 430.f, HeadGreen, GreenMat);
}

void ATrafficLight::ResetLight()
{
	State = 2;
	Remaining = 18.f;
}

void ATrafficLight::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	Remaining -= DeltaSeconds;
	if (Remaining <= 0.f)
	{
		if (State == 2)      { State = 1; Remaining = 3.f; }  // 绿 -> 黄
		else if (State == 1) { State = 0; Remaining = 15.f; } // 黄 -> 红
		else                 { State = 2; Remaining = 18.f; } // 红 -> 绿
	}

	const FLinearColor Dim(0.13f, 0.13f, 0.14f);
	RedMat->SetVectorParameterValue(FName("Color"), State == 0 ? FLinearColor(1.f, 0.05f, 0.02f) : Dim);
	YellowMat->SetVectorParameterValue(FName("Color"), State == 1 ? FLinearColor(1.f, 0.8f, 0.05f) : Dim);
	GreenMat->SetVectorParameterValue(FName("Color"), State == 2 ? FLinearColor(0.05f, 0.9f, 0.1f) : Dim);
	RedMat->SetScalarParameterValue(FName("EmissiveBoost"), State == 0 ? 5.0f : 0.0f);
	YellowMat->SetScalarParameterValue(FName("EmissiveBoost"), State == 1 ? 5.0f : 0.0f);
	GreenMat->SetScalarParameterValue(FName("EmissiveBoost"), State == 2 ? 5.0f : 0.0f);
}

// ---------------------------------------------------------------------------
// ATrafficManager
// ---------------------------------------------------------------------------
namespace
{
	// OBB 重叠近似：把 P2 变换到 P1 局部系后做 AABB 判断
	bool BoxesOverlap(const FVector& P1, float Yaw1, const FVector& P2, float Yaw2,
		float HalfLen1, float HalfWid1, float HalfLen2, float HalfWid2)
	{
		const float Rad = FMath::DegreesToRadians(Yaw1);
		const float Cos = FMath::Cos(Rad);
		const float Sin = FMath::Sin(Rad);
		const float DX = P2.X - P1.X;
		const float DY = P2.Y - P1.Y;
		const float LocalX = DX * Cos + DY * Sin;
		const float LocalY = -DX * Sin + DY * Cos;
		// 对向车头对车头时用长度和的一半做保守估计
		return FMath::Abs(LocalX) < (HalfLen1 + HalfLen2) * 0.92f &&
			FMath::Abs(LocalY) < (HalfWid1 + HalfWid2) * 0.88f;
	}

	float YawOfTangent(const FVector& T)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(T.Y, T.X));
	}
}

// ---------------------------------------------------------------------------
// ABicycle
// ---------------------------------------------------------------------------
ABicycle::ABicycle()
{
	// 由 TrafficManager 统一驱动，避免 Actor Tick 与管理器 Tick 重复移动。
	PrimaryActorTick.bCanEverTick = false;
	SetActorEnableCollision(false);
	SetActorHiddenInGame(true);

	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeAsset(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylAsset(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	static ConstructorHelpers::FObjectFinder<UMaterial> MatAsset(TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));

	auto MakePart = [&](UStaticMeshComponent*& Comp, const TCHAR* Name, UStaticMesh* Mesh, const FVector& Loc, const FVector& Scale, const FLinearColor& Color)
	{
		Comp = CreateDefaultSubobject<UStaticMeshComponent>(Name);
		Comp->SetStaticMesh(Mesh);
		Comp->SetRelativeLocation(Loc);
		Comp->SetRelativeScale3D(Scale);
		Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Comp->SetupAttachment(Root);
		UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(MatAsset.Object, this);
		D->SetVectorParameterValue(FName("Color"), Color);
		Comp->SetMaterial(0, D);
	};
	bool bFullRealisticBike = false;
	if (UStaticMesh* BikeFrameMesh = KeMuSanAssets::BicycleFrame())
	{
		bFullRealisticBike = true;
		Frame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Frame"));
		Frame->SetStaticMesh(BikeFrameMesh);
		Frame->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Frame->SetupAttachment(Root);
		Seat = Frame;
	}
	else
	{
		MakePart(Frame, TEXT("Frame"), CubeAsset.Object, FVector(0.f, 0.f, 60.f), FVector(0.08f, 1.6f, 0.08f), FLinearColor(0.12f, 0.13f, 0.15f));
		MakePart(Seat, TEXT("Seat"), CubeAsset.Object, FVector(0.f, 0.f, 85.f), FVector(0.15f, 0.25f, 0.06f), FLinearColor(0.08f, 0.09f, 0.10f));
	}

	if (!bFullRealisticBike)
	{
		auto MakeWheel = [&](UStaticMeshComponent*& Comp, const TCHAR* Name, const FVector& Loc)
		{
			Comp = CreateDefaultSubobject<UStaticMeshComponent>(Name);
			Comp->SetStaticMesh(CylAsset.Object);
			Comp->SetRelativeLocation(Loc);
			Comp->SetRelativeRotation(FRotator(0.f, 0.f, 90.f));
			Comp->SetRelativeScale3D(FVector(0.64f, 0.64f, 0.06f));
			Comp->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Comp->SetupAttachment(Root);
			UMaterialInstanceDynamic* D = UMaterialInstanceDynamic::Create(MatAsset.Object, this);
			D->SetVectorParameterValue(FName("Color"), FLinearColor(0.06f, 0.06f, 0.07f));
			Comp->SetMaterial(0, D);
		};
		MakeWheel(WheelF, TEXT("WheelF"), FVector(40.f, 0.f, 32.f));
		MakeWheel(WheelR, TEXT("WheelR"), FVector(-40.f, 0.f, 32.f));
	}
}

void ABicycle::Activate(const FVector& Pos, float YawDeg, float InSpeedMs)
{
	bActive = true;
	SpeedMs = InSpeedMs;
	SetActorLocationAndRotation(Pos * 100.f, FRotator(0.f, YawDeg, 0.f), false);
	SetActorHiddenInGame(false);
}

void ABicycle::Deactivate()
{
	bActive = false;
	SetActorHiddenInGame(true);
}

void ABicycle::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bActive) return;

	const FVector Fwd = GetActorRotation().Vector();
	SetActorLocation(GetActorLocation() + Fwd * (SpeedMs * 100.f) * DeltaSeconds);

	// Simple wobble animation
	if (FMath::Abs(SpeedMs) > 0.2f)
	{
		const float T = GetWorld()->GetTimeSeconds();
		Frame->SetRelativeRotation(FRotator(FMath::Sin(T * 8.f) * 2.5f, 0.f, 0.f));
	}
}

ATrafficManager::ATrafficManager()
{
	PrimaryActorTick.bCanEverTick = true;
	SetActorEnableCollision(false);
}

void ATrafficManager::Setup(const FRouteTrack* InTrack)
{
	Track = InTrack;
	ScenarioName = TEXT("road_test_default");
	if (FParse::Value(FCommandLine::Get(), TEXT("traffic-scenario="), ScenarioName))
	{
		ScenarioName.TrimStartAndEndInline();
	}
	ScenarioSeed = 20260823;
	FParse::Value(FCommandLine::Get(), TEXT("traffic-seed="), ScenarioSeed);
	ScenarioRandom.Initialize(ScenarioSeed);
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] scenario=%s seed=%d"), *ScenarioName, ScenarioSeed);

	if (CarPool.Num() == 0)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		for (int32 i = 0; i < 28; ++i) // 扩充环境社会车辆池至28辆，支撑复杂车水马龙路况
		{
			AAICar* Car = GetWorld()->SpawnActor<AAICar>(FVector(0.f, 0.f, -100.f), FRotator::ZeroRotator, Params);
			if (Car) { if(i%6==0)Car->MakeHeavyTruck(); CarPool.Add(Car); }
		}
		for (int32 i = 0; i < 8; ++i) // 扩充自行车至8辆
		{
			ABicycle* Bike = GetWorld()->SpawnActor<ABicycle>(FVector(0.f, 0.f, -200.f), FRotator::ZeroRotator, Params);
			if (Bike) { BikePool.Add(Bike); }
		}
		MeetingCar = AcquireCar();
		SlowCar = AcquireCar();
		Crosser = AcquireCar();

		// 路侧规范停放社会车辆（营造真实城市街景）
		auto SpawnParked = [&](const FVector& Pos, float Yaw)
		{
			AAICar* P = GetWorld()->SpawnActor<AAICar>(Pos, FRotator(0.f, Yaw, 0.f), Params);
			if (P) { P->Activate(0.f); P->SetPose(Pos, Yaw); ParkedCars.Add(P); }
		};
		using namespace RoadLayout;
		SpawnParked(FVector(45.f, -6.4f, 0.25f), 0.f);      // 起点东段商铺前
		SpawnParked(FVector(62.f, -6.4f, 0.25f), 0.f);
		SpawnParked(FVector(240.f, -6.4f, 0.25f), 0.f);     // 学校区域南侧泊位
		SpawnParked(FVector(255.f, -6.4f, 0.25f), 0.f);
		SpawnParked(FVector(305.f, -6.4f, 0.25f), 0.f);     // 公交车站后方泊位
		SpawnParked(FVector(320.f, -6.4f, 0.25f), 0.f);
		SpawnParked(FVector(526.4f, 85.f, 0.25f), 90.f);    // 北段路侧停放车
		SpawnParked(FVector(526.4f, 160.f, 0.25f), 90.f);
		SpawnParked(FVector(470.f, 313.6f, 0.25f), 180.f);  // 西段商住楼前
		SpawnParked(FVector(448.f, 313.6f, 0.25f), 180.f);
		SpawnParked(FVector(280.f, 313.6f, 0.25f), 180.f);

		CrosserFrom = FVector(CrossStreet1X, -70.f, 0.25f);
		CrosserTo = FVector(CrossStreet1X, 150.f, 0.25f);
		CrosserFrom2 = FVector(CrossStreet2X, 290.f, 0.25f);
		CrosserTo2 = FVector(CrossStreet2X, 350.f, 0.25f);
		CrosserSpeed = 9.f;
	}
}

AAICar* ATrafficManager::AcquireCar()
{
	for (AAICar* Car : CarPool)
	{
		if (Car && !Ambients.ContainsByPredicate([Car](const FAmbientCar& A) { return A.Car == Car; }) &&
			Car != MeetingCar && Car != SlowCar && Car != Crosser)
		{
			return Car;
		}
	}
	return nullptr;
}

void ATrafficManager::RecycleCar(AAICar* Car)
{
	if (Car)
	{
		Car->Deactivate();
	}
	Ambients.RemoveAll([Car](const FAmbientCar& A) { return A.Car == Car; });
}

void ATrafficManager::SetActive(bool bInActive)
{
	bActive = bInActive;
	if (!bActive)
	{
		for (FAmbientCar& A : Ambients)
		{
			if (A.Car)
			{
				A.Car->Deactivate();
			}
		}
		Ambients.Reset();
		for (ABicycle* B : BikePool)
		{
			if (B) B->Deactivate();
		}
	}
}

void ATrafficManager::UpdatePlayer(const FVector& InPos, const FVector& InHeading, float InPlayerS, bool bOnReturn,
	float InPlayerSpeedKmh, bool bInPlayerStopped, int32 InTrafficLightState, float InTrafficLightRemaining,
	bool bInPedestrianWaiting, bool bInPedestrianCrossing)
{
	PlayerPos = InPos;
	PlayerHeading = InHeading;
	PlayerS = InPlayerS;
	bPlayerOnReturn = bOnReturn;
	PlayerSpeedKmh = InPlayerSpeedKmh;
	bPlayerStopped = bInPlayerStopped;
	TrafficLightState = InTrafficLightState;
	TrafficLightRemaining = InTrafficLightRemaining;
	bPedestrianWaiting = bInPedestrianWaiting;
	bPedestrianCrossing = bInPedestrianCrossing;
}

void ATrafficManager::SetPedestrian(APedestrian* InPedestrian)
{
	PedestrianActor = InPedestrian;
}

float ATrafficManager::GetRecommendedSpeedKmh() const
{
	if (TrafficLightState == 0 && IsPlayerApproachingCrosswalk())
	{
		return 0.f;
	}
	if (bPedestrianWaiting || bPedestrianCrossing)
	{
		return 0.f;
	}
	if (IsPlayerApproachingCrosswalk())
	{
		return RoadLayout::ZoneLimit;
	}
	return RoadLayout::GeneralLimit;
}

void ATrafficManager::ResetTraffic()
{
	bScenarioStarted = false;
	bCrosswalkVehiclesActivated = false;
	PlayerYieldTimer = 0.f;
	CrosswalkYieldTimer = 0.f;
	ScenarioRandom.Initialize(ScenarioSeed);
	for (FAmbientCar& A : Ambients)
	{
		if (A.Car)
		{
			A.Car->Deactivate();
		}
	}
	Ambients.Reset();
	if (MeetingCar)
	{
		MeetingCar->Deactivate();
	}
	if (SlowCar)
	{
		SlowCar->Deactivate();
	}
	if (Crosser)
	{
		Crosser->Deactivate();
	}
	for (ABicycle* B : BikePool)
	{
		if (B) B->Deactivate();
	}
	BikeSpawnTimer = 3.f;
	SpawnTimer = 3.f;
	CrossCooldown = 0.f;
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] reset scenario=%s seed=%d"), *ScenarioName, ScenarioSeed);
}

void ATrafficManager::SpawnMeetingCar(float InPlayerS)
{
	if (!Track || !MeetingCar)
	{
		return;
	}
	// 对向来车：逆路线行驶，位于其自身前进方向的右侧车道
	MeetingCar->Activate(30.f);
	const float SpawnS = FMath::Min(InPlayerS + 150.f, Track->GetMainLength() - 40.f);
	MeetingCar->SetPose(Track->LocAtS(SpawnS, -RoadLayout::LaneWidth * 0.5f), YawOfTangent(-Track->TangentAtS(SpawnS)));
	FAmbientCar A;
	A.Car = MeetingCar;
	A.S = SpawnS;
	A.Dir = -1;
	A.CruiseMs = 30.f / 3.6f;
	bool bFound = false;
	for (FAmbientCar& Existing : Ambients)
	{
		if (Existing.Car == MeetingCar)
		{
			Existing = A;
			bFound = true;
			break;
		}
	}
	if (!bFound)
	{
		Ambients.Add(A);
	}
}

bool ATrafficManager::IsMeetingCarActive() const
{
	return MeetingCar && MeetingCar->IsActive();
}

void ATrafficManager::SpawnSlowCar(float InPlayerS)
{
	if (!Track || !SlowCar)
	{
		return;
	}
	// 同车道前方低速车
	SlowCar->Activate(13.f);
	const float SpawnS = InPlayerS + 70.f;
	SlowCar->SetPose(Track->LocAtS(SpawnS, RoadLayout::LaneWidth * 0.5f), YawOfTangent(Track->TangentAtS(SpawnS)));
	FAmbientCar A;
	A.Car = SlowCar;
	A.S = SpawnS;
	A.Dir = 1;
	A.CruiseMs = 13.f / 3.6f;
	bool bFound = false;
	for (FAmbientCar& Existing : Ambients)
	{
		if (Existing.Car == SlowCar)
		{
			Existing = A;
			bFound = true;
			break;
		}
	}
	if (!bFound)
	{
		Ambients.Add(A);
	}
}

bool ATrafficManager::IsSlowCarActive() const
{
	return SlowCar && SlowCar->IsActive();
}

float ATrafficManager::GetSlowCarS() const
{
	for (const FAmbientCar& A : Ambients)
	{
		if (A.Car == SlowCar)
		{
			return A.S;
		}
	}
	return -1000.f;
}

void ATrafficManager::TrySpawnScenarioTraffic()
{
	if (bScenarioStarted || !Track)
	{
		return;
	}
	bScenarioStarted = true;

	const bool bEmpty = ScenarioName.Equals(TEXT("empty"), ESearchCase::IgnoreCase);
	const bool bCrosswalk = ScenarioName.Equals(TEXT("crosswalk_yield"), ESearchCase::IgnoreCase) ||
		ScenarioName.Equals(TEXT("pedestrian_yield"), ESearchCase::IgnoreCase);
	const bool bFollow = ScenarioName.Equals(TEXT("follow_and_meet"), ESearchCase::IgnoreCase);
	const bool bFull = ScenarioName.Equals(TEXT("full_mix"), ESearchCase::IgnoreCase) ||
		ScenarioName.Equals(TEXT("road_test_default"), ESearchCase::IgnoreCase);

	if (bEmpty)
	{
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] scenario traffic disabled"));
		return;
	}

	auto AddScripted = [&](float S, int32 Dir, float SpeedKmh, const TCHAR* RoleName)
	{
		if (!Track || S < 24.f || S > Track->GetMainLength() - 24.f)
		{
			return;
		}
		AAICar* Car = AcquireCar();
		if (!Car)
		{
			return;
		}
		FAmbientCar A;
		A.Car = Car;
		A.S = S;
		A.Dir = Dir;
		A.CruiseMs = SpeedKmh / 3.6f;
		Car->Activate(SpeedKmh);
		const float Lateral = Dir > 0 ? RoadLayout::LaneWidth * 0.5f : -RoadLayout::LaneWidth * 0.5f;
		const FVector Pos = Track->LocAtS(S, Lateral);
		const FVector Tangent = Track->TangentAtS(S) * static_cast<float>(Dir);
		Car->SetPose(Pos, YawOfTangent(Tangent));
		Ambients.Add(A);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] scripted_vehicle role=%s s=%.1f dir=%d speed=%.1f"), RoleName, S, Dir, SpeedKmh);
	};

	if (bCrosswalk)
	{
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] crosswalk_vehicle_trigger=waiting_or_crossing"));
	}
	else if (bFollow)
	{
		AddScripted(PlayerS + 48.f, 1, 22.f, TEXT("following_target"));
		AddScripted(RoadLayout::MeetingStartS + 70.f, -1, 30.f, TEXT("meeting_target"));
	}
	else if (bFull)
	{
		AddScripted(32.f, 1, 22.f, TEXT("same_direction_slow")); // 前方同向慢速引导车（距考生32m，清晰可见）
		AddScripted(48.f, -1, 30.f, TEXT("oncoming_close"));      // 对向近距离交会车（距考生48m，迎面错车）
		AddScripted(110.f, -1, 32.f, TEXT("oncoming_mid"));       // 连续对向错车流
		AddScripted(170.f, -1, 34.f, TEXT("oncoming_far"));
		AddScripted(260.f, 1, 28.f, TEXT("same_direction_mid"));
		AddScripted(340.f, -1, 30.f, TEXT("oncoming_3"));
		AddScripted(420.f, 1, 26.f, TEXT("same_direction_far"));

		// 起点附近路侧顺行自行车（增强复杂交通参与者交互）
		if (BikePool.Num() > 0 && BikePool[0] && !BikePool[0]->IsActive())
		{
			const FVector BikePos = Track->LocAtS(22.f, -(RoadLayout::RoadHalfWidth - .5f));
			const FVector BikeTan = Track->TangentAtS(22.f);
			BikePool[0]->Activate(BikePos, FMath::RadiansToDegrees(FMath::Atan2(BikeTan.Y, BikeTan.X)), 4.0f);
		}
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("[KeMuSanTraffic] unknown scenario=%s, using full_mix layout"), *ScenarioName);
		AddScripted(32.f, 1, 22.f, TEXT("same_direction_slow"));
		AddScripted(48.f, -1, 30.f, TEXT("oncoming_close"));
		AddScripted(110.f, -1, 32.f, TEXT("oncoming_mid"));
	}
}

void ATrafficManager::ActivateCrosswalkScenarioTraffic()
{
	if (bCrosswalkVehiclesActivated || !Track || !PedestrianActor)
	{
		return;
	}

	const bool bCrosswalkScenario = ScenarioName.Equals(TEXT("crosswalk_yield"), ESearchCase::IgnoreCase) ||
		ScenarioName.Equals(TEXT("pedestrian_yield"), ESearchCase::IgnoreCase);
	if (!bCrosswalkScenario || !(PedestrianActor->IsWaiting() || PedestrianActor->IsCrossing()))
	{
		return;
	}

	bCrosswalkVehiclesActivated = true;
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] crosswalk_traffic_activated player_s=%.1f"), PlayerS);

	auto AddCrosswalkVehicle = [&](float S, int32 Dir, float SpeedKmh, const TCHAR* RoleName)
	{
		AAICar* Car = AcquireCar();
		if (!Car)
		{
			UE_LOG(LogTemp, Error, TEXT("[KeMuSanTraffic] crosswalk_vehicle_pool_exhausted role=%s"), RoleName);
			return;
		}

		FAmbientCar A;
		A.Car = Car;
		A.S = S;
		A.Dir = Dir;
		A.CruiseMs = SpeedKmh / 3.6f;
		Car->Activate(SpeedKmh);
		const float Lateral = Dir > 0 ? RoadLayout::LaneWidth * 0.5f : -RoadLayout::LaneWidth * 0.5f;
		Car->SetPose(Track->LocAtS(S, Lateral), YawOfTangent(Track->TangentAtS(S) * static_cast<float>(Dir)));
		Ambients.Add(A);
		UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] scripted_vehicle role=%s s=%.1f dir=%d speed=%.1f"), RoleName, S, Dir, SpeedKmh);
	};

	// Both vehicles begin inside the deterministic crosswalk conflict window.
	AddCrosswalkVehicle(RoadLayout::CrosswalkS - 14.f, 1, 24.f, TEXT("crosswalk_follow"));
	AddCrosswalkVehicle(RoadLayout::CrosswalkS + 14.f, -1, 30.f, TEXT("crosswalk_oncoming"));
}

void ATrafficManager::TrySpawnAmbient()
{
	if (!Track || Ambients.Num() >= 16 || ScenarioName.Equals(TEXT("empty"), ESearchCase::IgnoreCase))
	{
		return;
	}

	FAmbientCar A;
	A.Dir = (ScenarioRandom.FRand() < 0.60f) ? -1 : 1;

	if (A.Dir < 0)
	{
		// 对向车：出现在考生前方远处（80~220m），产生连续会车动态
		A.S = PlayerS + ScenarioRandom.FRandRange(80.f, 220.f);
		A.CruiseMs = ScenarioRandom.FRandRange(28.f, 42.f) / 3.6f;
	}
	else
	{
		// 同向车：与考生保持合理前后跟驰距离（50~140m）
		A.S = PlayerS + ScenarioRandom.FRandRange(50.f, 140.f);
		A.CruiseMs = ScenarioRandom.FRandRange(22.f, 36.f) / 3.6f;
	}

	// 避免干扰考试事件区
	if (A.S > RoadLayout::MeetingStartS - 25.f && A.S < RoadLayout::MeetingEndS + 15.f)
	{
		return;
	}
	if (A.S > RoadLayout::OvertakeStartS - 25.f && A.S < RoadLayout::OvertakeEndS + 15.f)
	{
		return;
	}
	// 避免同车道过密重叠
	for (const FAmbientCar& Other : Ambients)
	{
		if (Other.Dir == A.Dir && FMath::Abs(Other.S - A.S) < 28.f)
		{
			return;
		}
	}
	if (A.S < 25.f || A.S > Track->GetMainLength() - 25.f)
	{
		return;
	}

	AAICar* Car = AcquireCar();
	if (!Car)
	{
		return;
	}
	Car->Activate(A.CruiseMs * 3.6f);
	A.Car = Car;
	Ambients.Add(A);
	UE_LOG(LogTemp, Verbose, TEXT("[KeMuSanTraffic] ambient_spawn s=%.1f dir=%d speed=%.1f"), A.S, A.Dir, A.CruiseMs * 3.6f);
}

void ATrafficManager::TickAmbient(float DT)
{
	const float LatOffset = RoadLayout::LaneWidth * 0.5f;

	for (int32 i = Ambients.Num() - 1; i >= 0; --i)
	{
		FAmbientCar& A = Ambients[i];
		if (!A.Car)
		{
			Ambients.RemoveAtSwap(i);
			continue;
		}
		// 会车车和超车目标由 TickScripted 单独驱动，不能在这里移动两次。
		if (A.Car == MeetingCar || A.Car == SlowCar)
		{
			continue;
		}

		// 与考生距离过远则回收；驶出主线边界也回收。
		const bool bBehindFar = (A.Dir > 0) ? (A.S < PlayerS - 90.f) : (A.S > PlayerS + 90.f || A.S < PlayerS - 280.f);
		const bool bAheadFar = A.S > PlayerS + 320.f;
		if (bBehindFar || bAheadFar || A.S < 12.f || A.S > Track->GetMainLength() - 12.f)
		{
			RecycleCar(A.Car);
			continue;
		}

		float TargetMs = A.CruiseMs;
		if (A.Dir > 0)
		{
			// IDM（Intelligent Driver Model）平滑跟驰：保持安全时距与最小净距，消除急停抽搐
			const float Gap = A.S - PlayerS;
			A.bFollowing = Gap > 0.f && Gap < 45.f;
			if (A.bFollowing)
			{
				const float CurCarSpeed = A.Car->GetPhysicsBody()
					? static_cast<float>(FVector::DotProduct(A.Car->GetPhysicsBody()->GetPhysicsLinearVelocity(), A.Car->GetActorForwardVector()) * 0.01f)
					: A.CruiseMs;
				const float PlayerMs = PlayerSpeedKmh / 3.6f;
				const float S0 = 8.0f;      // 最小静止安全净距 (m)
				const float HeadwayT = 1.6f; // 期望车头时距 (s)
				const float DeltaV = CurCarSpeed - PlayerMs;
				const float DesiredGap = S0 + FMath::Max(0.f, CurCarSpeed * HeadwayT + CurCarSpeed * DeltaV / (2.f * FMath::Sqrt(1.6f * 2.5f)));
				const float FreeTerm = 1.f - FMath::Pow(FMath::Clamp(CurCarSpeed / FMath::Max(0.5f, A.CruiseMs), 0.f, 1.5f), 4.f);
				const float IntTerm = FMath::Square(DesiredGap / FMath::Max(2.0f, Gap));
				const float IdmAccel = FMath::Clamp(1.6f * (FreeTerm - IntTerm), -4.5f, 1.8f);
				TargetMs = FMath::Clamp(CurCarSpeed + IdmAccel * DT, 0.f, A.CruiseMs);
			}
		}
		if (A.bYielding)
		{
			TargetMs = 0.f;
		}

		if (A.bFollowing != A.bLastFollowing || A.bYielding != A.bLastYielding)
		{
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] vehicle_policy s=%.1f dir=%d following=%d yielding=%d gap_to_player=%.1f"),
				A.S, A.Dir, A.bFollowing ? 1 : 0, A.bYielding ? 1 : 0, A.S - PlayerS);
			A.bLastFollowing = A.bFollowing;
			A.bLastYielding = A.bYielding;
		}

		A.Car->SetSpeedMs(TargetMs);
		A.S=Track->Project(A.Car->GetActorLocation()*.01f,A.Car->GetActorForwardVector()*static_cast<float>(A.Dir)).S;
 A.S += A.Dir * TargetMs * DT;

		const FVector Pos = Track->LocAtS(A.S, A.Dir > 0 ? LatOffset : -LatOffset);
		const FVector Tangent = Track->TangentAtS(A.S) * static_cast<float>(A.Dir);
		A.Car->SetPose(Pos, YawOfTangent(Tangent));
	}
}

void ATrafficManager::TickScripted(float DT)
{
	// 会车车：驶过考生后回收
	for (int32 i = Ambients.Num() - 1; i >= 0; --i)
	{
		FAmbientCar& A = Ambients[i];
		if (A.Car != MeetingCar)
		{
			continue;
		}
		const float TargetMs = A.bYielding ? 0.f : A.CruiseMs;
 A.Car->SetSpeedMs(TargetMs);
		A.S=Track->Project(A.Car->GetActorLocation()*.01f,A.Car->GetActorForwardVector()*static_cast<float>(A.Dir)).S;
 A.S += A.Dir * TargetMs * DT;
		const FVector Pos = Track->LocAtS(A.S, A.Dir > 0 ? RoadLayout::LaneWidth * 0.5f : -RoadLayout::LaneWidth * 0.5f);
		const FVector Tangent = Track->TangentAtS(A.S) * static_cast<float>(A.Dir);
		A.Car->SetPose(Pos, YawOfTangent(Tangent));

		if (A.S < PlayerS - 70.f)
		{
			MeetingCar->Deactivate();
			Ambients.RemoveAtSwap(i);
		}
	}

	// 超车慢车：低速前行，被超越一段距离后回收
	for (int32 i = Ambients.Num() - 1; i >= 0; --i)
	{
		FAmbientCar& A = Ambients[i];
		if (A.Car != SlowCar)
		{
			continue;
		}
		const float TargetMs=A.bYielding?0.f:A.CruiseMs;
 A.Car->SetSpeedMs(TargetMs);
 A.S=Track->Project(A.Car->GetActorLocation()*.01f,A.Car->GetActorForwardVector()*static_cast<float>(A.Dir)).S;
 A.S += A.Dir * TargetMs * DT;
		const FVector Pos = Track->LocAtS(A.S, RoadLayout::LaneWidth * 0.5f);
		const FVector Tangent = Track->TangentAtS(A.S);
		A.Car->SetPose(Pos, YawOfTangent(Tangent));

		if (A.S > PlayerS + 50.f || A.S > RoadLayout::OvertakeEndS + 40.f)
		{
			SlowCar->Deactivate();
			Ambients.RemoveAtSwap(i);
		}
	}
}

void ATrafficManager::NotifyLightRed(bool bPlayerNearStopLine)
{
	if (bPlayerNearStopLine && TrafficLightState == 0)
	{
		TrySpawnCrosser();
	}
}

void ATrafficManager::TrySpawnCrosser()
{
	if (!Crosser || !Track || CrossCooldown > 0.f || Crosser->IsActive())
	{
		return;
	}
	// 红灯时横向车拥有优先权；固定随机流保证同一 seed 的方向一致。
	const bool bFromNorth = (ScenarioRandom.FRand() < 0.5f);
	Crosser->InitRoute(bFromNorth ? CrosserTo : CrosserFrom, bFromNorth ? CrosserFrom : CrosserTo, CrosserSpeed * 3.6f);
	CrossCooldown = 4.f;
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] crosser_spawn direction=%s light_remaining=%.1f"),
		bFromNorth ? TEXT("north_to_south") : TEXT("south_to_north"), TrafficLightRemaining);
}

void ATrafficManager::TickCrosser(float DT)
{
	if (!Crosser || !Crosser->IsActive())
	{
		return;
	}
	Crosser->Tick(DT); // 直线模式由管理器显式驱动
	if (!Crosser->IsActive())
	{
		CrossCooldown = 6.f;
	}
}

bool ATrafficManager::IsPlayerApproachingCrosswalk() const
{
	return !bPlayerOnReturn && PlayerS > RoadLayout::CrosswalkS - 42.f && PlayerS < RoadLayout::CrosswalkS + 14.f;
}

bool ATrafficManager::IsPlayerStoppedForCrosswalk() const
{
	return IsPlayerApproachingCrosswalk() && bPlayerStopped && PlayerSpeedKmh < 1.2f;
}

void ATrafficManager::UpdatePedestrianPolicy(float DT)
{
	if (!PedestrianActor)
	{
		return;
	}

	if (PedestrianActor->IsWaiting())
	{
		if (IsPlayerStoppedForCrosswalk())
		{
			CrosswalkYieldTimer += DT;
		}
		else
		{
			CrosswalkYieldTimer = FMath::Max(0.f, CrosswalkYieldTimer - DT * 2.f);
		}

		// 车辆已稳定停车后才放行，避免行人在车辆尚未减速时踏入冲突区。
		if (CrosswalkYieldTimer >= 0.6f ||
			(!IsPlayerApproachingCrosswalk() && PlayerS > RoadLayout::CrosswalkS + 8.f))
		{
			PedestrianActor->ReleaseCrossing();
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] pedestrian_release progress=%.2f player_s=%.1f player_speed=%.1f"),
				PedestrianActor->GetProgress01(), PlayerS, PlayerSpeedKmh);
		}
	}
	else if (PedestrianActor->IsCrossing())
	{
		CrosswalkYieldTimer = 0.f;
	}

	// APedestrian 关闭自身 Tick，由 TrafficManager 保证单一时钟和可复现顺序。
	PedestrianActor->Tick(DT);
}

void ATrafficManager::ApplyVehiclePolicy(float DT)
{
	// Read the actor state directly as well as the controller snapshot. Actor tick order
	// can make the snapshot one frame stale exactly when a pedestrian is released.
	const bool bPedestrianQueued = bPedestrianWaiting || (PedestrianActor && PedestrianActor->IsWaiting());
	const bool bPedestrianInConflict = bPedestrianCrossing ||
		(PedestrianActor && (PedestrianActor->IsCrossing() || PedestrianActor->IsOnRoad(164.f, RoadLayout::RoadHalfWidth)));
	const bool bCrosswalkApproach = bPedestrianQueued || bPedestrianInConflict;

	for (FAmbientCar& A : Ambients)
	{
		if (!A.Car || A.Car == Crosser)
		{
			continue;
		}
		A.bYielding = false;

		if (bCrosswalkApproach)
		{
			const bool bSameDirectionApproach = A.Dir > 0 && A.S < RoadLayout::CrosswalkS &&
				RoadLayout::CrosswalkS - A.S < 28.f;
			const bool bOncomingApproach = A.Dir < 0 && A.S > RoadLayout::CrosswalkS &&
				A.S - RoadLayout::CrosswalkS < 28.f;
			const bool bCrosswalkScenario = ScenarioName.Equals(TEXT("crosswalk_yield"), ESearchCase::IgnoreCase) ||
				ScenarioName.Equals(TEXT("pedestrian_yield"), ESearchCase::IgnoreCase);
			const bool bScriptedCrosswalkApproach = bCrosswalkScenario &&
				FMath::Abs(A.S - RoadLayout::CrosswalkS) < 60.f;
			A.bYielding = bSameDirectionApproach || bOncomingApproach || bScriptedCrosswalkApproach;
		}

		if (A.bYielding && !A.bLastYielding)
		{
			UE_LOG(LogTemp, Log, TEXT("[KeMuSanTraffic] pedestrian_vehicle_yield s=%.1f dir=%d"), A.S, A.Dir);
		}

		// 红灯停止线前，社会车辆也必须停在停止线后，不占用斑马线。
		if (TrafficLightState == 0)
		{
			const bool bApproachStopLine = (A.Dir > 0 && A.S < RoadLayout::StopLineS && RoadLayout::StopLineS - A.S < 22.f) ||
				(A.Dir < 0 && A.S > RoadLayout::StopLineS && A.S - RoadLayout::StopLineS < 22.f);
			A.bYielding = A.bYielding || bApproachStopLine;
		}
	}

	if (Crosser && Crosser->IsActive() && bPlayerStopped)
	{
		// 横向车通过时不被考生车辆抢行打断；这里只记录决策，车辆本身走完路线。
		UE_LOG(LogTemp, Verbose, TEXT("[KeMuSanTraffic] crosser_has_priority remaining=%.1f"), TrafficLightRemaining);
	}
}

bool ATrafficManager::HitsPlayer(const FVector&,float) const
{
 const APlayerController* PC=GetWorld()->GetFirstPlayerController();
 const AKeMuSanPawn* Player=PC?Cast<AKeMuSanPawn>(PC->GetPawn()):nullptr;
 return Player && GetWorld()->GetTimeSeconds()-Player->GetLastVehicleHitTime()<.5f;
}

bool ATrafficManager::HitsPedestrian(const FVector& InPlayerPos) const
{
	if (!PedestrianActor || !PedestrianActor->IsCrossing())
	{
		return false;
	}
	return FVector::DistSquared2D(InPlayerPos, PedestrianActor->GetLocation() * 0.01f) < FMath::Square(3.2f);
}

bool ATrafficManager::HitsBicycle(const FVector& InPlayerPos, float PlayerYawDeg) const
{
	for (const ABicycle* Bike : BikePool)
	{
		if (!Bike || !Bike->IsActive())
		{
			continue;
		}
		if (BoxesOverlap(InPlayerPos, PlayerYawDeg, Bike->GetLocation() * 0.01f, Bike->GetHeadingDeg(), 2.15f, 0.98f, 0.75f, 0.45f))
		{
			return true;
		}
	}
	return false;
}

void ATrafficManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bActive || !Track)
	{
		return;
	}

	TrySpawnScenarioTraffic();
	UpdatePedestrianPolicy(DeltaSeconds);
	ActivateCrosswalkScenarioTraffic();
	ApplyVehiclePolicy(DeltaSeconds);

	// 定期补充环境车流
	SpawnTimer -= DeltaSeconds;
	if (SpawnTimer <= 0.f)
	{
		SpawnTimer = ScenarioRandom.FRandRange(1.5f, 4.f);
		TrySpawnAmbient();
	}

	TickAmbient(DeltaSeconds);
	TickScripted(DeltaSeconds);
	TickCrosser(DeltaSeconds);
	TickBikes(DeltaSeconds);

	// Periodic bike spawning
	BikeSpawnTimer -= DeltaSeconds;
	if (BikeSpawnTimer <= 0.f)
	{
		BikeSpawnTimer = ScenarioRandom.FRandRange(6.f, 14.f);
		TrySpawnBike(DeltaSeconds);
	}

	CrossCooldown = FMath::Max(0.f, CrossCooldown - DeltaSeconds);

	// 同步车外骨骼行人传感节点可视化（默认关闭，开启 I 键或碰撞后高亮显示）
	if (PedestrianActor)
	{
		bool bShowPedNodes = false;
		int32 MaxA = 0, HeadA = 0, ChestA = 0, PelvisA = 0, LegA = 0;
		if (APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr)
		{
			if (AKeMuSanPawn* Player = Cast<AKeMuSanPawn>(PC->GetPawn()))
			{
				if (UDummyInjurySensorComponent* Sensor = Player->GetInjurySensor())
				{
					const FPedestrianInjuryReport& R = Sensor->GetPedestrianReport();
					bShowPedNodes = (Player->GetInjuryHudMode() > 0) || R.bTriggered;
					MaxA = R.MaxAIS;
					HeadA = R.HeadAIS;
					ChestA = R.ChestAIS;
					PelvisA = R.PelvisAIS;
					LegA = R.LegAIS;
				}
			}
		}
		PedestrianActor->UpdateSensorVisuals(bShowPedNodes, MaxA, HeadA, ChestA, PelvisA, LegA);
	}
}

void ATrafficManager::TrySpawnBike(float DT)
{
	if (!Track || BikePool.Num() == 0) return;

	for (ABicycle* B : BikePool)
	{
		if (B && !B->IsActive())
		{
			// Spawn on sidewalk near player
			const float SideMul = (ScenarioRandom.FRand() < 0.5f) ? 1.f : -1.f;
			const float S = PlayerS + ScenarioRandom.FRandRange(40.f, 200.f);
			if (S < 20.f || S > Track->TotalLength() - 20.f) return;

			const FVector Pos = Track->LocAtS(S, SideMul * (RoadLayout::RoadHalfWidth - .5f));
			const FVector Tan = Track->TangentAtS(S) * ((ScenarioRandom.FRand() < 0.5f) ? 1.f : -1.f);
			B->Activate(Pos, FMath::RadiansToDegrees(FMath::Atan2(Tan.Y, Tan.X)), 4.5f + ScenarioRandom.FRandRange(0.f, 3.f));
			break;
		}
	}
}

void ATrafficManager::TickBikes(float DT)
{
	for (ABicycle* B : BikePool)
	{
		if (B && B->IsActive())
		{
			B->Tick(DT);
			const FVector BLoc = B->GetLocation();
			// Recycle if far from player (校准为400米比较)
			if (FVector::DistSquared(BLoc * 0.01f, PlayerPos) > FMath::Square(400.f))
			{
				B->Deactivate();
			}
		}
	}
}
