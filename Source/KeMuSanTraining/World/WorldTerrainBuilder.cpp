#include "WorldTerrainBuilder.h"

#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "RoadBuilder.h"
#include "RoadLayout.h"
#include "VehicleAssetRegistry.h"

namespace
{
	// 地形覆盖：X ∈ [-1200, 2000] (3200m), Y ∈ [-1100, 1600] (2700m) ≈ 8.64 km²
	constexpr float WorldMinX = -1200.f;
	constexpr float WorldMaxX = 2000.f;
	constexpr float WorldMinY = -1100.f;
	constexpr float WorldMaxY = 1600.f;
	constexpr int32 GridX = 96;
	constexpr int32 GridY = 84;

	constexpr float RiverCenterX = 845.f;
	constexpr float RiverHalfWidth = 75.f;

	float SmoothStep01(float Edge0, float Edge1, float X)
	{
		const float T = FMath::Clamp((X - Edge0) / FMath::Max(0.001f, Edge1 - Edge0), 0.f, 1.f);
		return T * T * (3.f - 2.f * T);
	}

	float HashNoise(float X, float Y)
	{
		return FMath::Sin(X * 0.0063f + Y * 0.0041f) * 0.5f +
			FMath::Cos(X * 0.0117f - Y * 0.0093f) * 0.3f +
			FMath::Sin((X + Y) * 0.0191f) * 0.2f;
	}
}

float FWorldTerrainBuilder::SampleHeightMeters(float X, float Y)
{
	// 1. 平坦核心城市场地与外环快速路走廊：绝不漫过任何道路
	const float DistFromCoreX = FMath::Max(0.f, FMath::Max(-410.f - X, X - 1220.f));
	const float DistFromCoreY = FMath::Max(0.f, FMath::Max(-460.f - Y, Y - 720.f));
	const float DistFromFlat = FMath::Sqrt(DistFromCoreX * DistFromCoreX + DistFromCoreY * DistFromCoreY);

	// 2. 东侧大江河道槽（贯穿南北，在桥面下方平滑下切 -5.5m）
	float RiverCut = 0.f;
	const float RiverDx = FMath::Abs(X - RiverCenterX);
	if (RiverDx < RiverHalfWidth + 45.f)
	{
		RiverCut = (1.f - SmoothStep01(RiverHalfWidth - 18.f, RiverHalfWidth + 42.f, RiverDx)) * -5.4f;
	}

	// 3. 西侧生态湖泊槽（避开原核心考道与外环快速路）
	float LakeCut = 0.f;
	const float LakeDist = FVector2D((X + 205.f) / 108.f, (Y - 165.f) / 120.f).Size();
	if (LakeDist < 1.35f)
	{
		LakeCut = (1.f - SmoothStep01(0.65f, 1.25f, LakeDist)) * -2.6f;
	}

	// 4. 外围四面巍峨群山与雪峰（90~235m 起伏）
	float MountainH = 0.f;
	if (DistFromFlat > 1.f)
	{
		const float Blend = SmoothStep01(0.f, 420.f, DistFromFlat);
		const float N1 = (HashNoise(X, Y) + 1.0f) * 0.5f;
		const float N2 = (FMath::Sin(X * 0.0029f) * FMath::Cos(Y * 0.0033f) + 1.0f) * 0.5f;
		const float Ridge = FMath::Pow(FMath::Clamp(0.45f + N1 * 0.55f + N2 * 0.35f, 0.f, 1.4f), 1.45f);
		MountainH = Blend * (38.f + Ridge * 165.f);
	}

	const float BaseFlat = -0.24f;
	return BaseFlat + MountainH + RiverCut + LakeCut;
}

FColor FWorldTerrainBuilder::ComputeTerrainColor(float X, float Y, float H, float Slope)
{
	// 物理贴图权重顶点色（驱动 M_KeMuSan_Terrain 三层 World-Aligned 真实摄影贴图混合）：
	// R = 岩石/陡坡/河滩砂石权重, G = 草地权重, B = 高峰白雪权重
	float RockW = 0.f;
	float SnowW = 0.f;
	if (H < -0.55f)
	{
		// 河床与江岸卵石砂滩
		RockW = SmoothStep01(-0.55f, -1.6f, H);
	}
	else if (H > 110.f)
	{
		SnowW = SmoothStep01(110.f, 155.f, H);
		RockW = FMath::Clamp((Slope - 0.18f) * 2.5f, 0.f, 0.65f);
	}
	else if (H > 18.f)
	{
		RockW = FMath::Clamp(SmoothStep01(45.f, 95.f, H) * 0.75f + SmoothStep01(0.22f, 0.45f, Slope) * 0.85f, 0.f, 1.f);
	}
	const float GrassW = FMath::Clamp(1.0f - RockW * 0.85f - SnowW, 0.f, 1.f);
	return FColor(
		static_cast<uint8>(FMath::Clamp(RockW, 0.f, 1.f) * 255.f),
		static_cast<uint8>(FMath::Clamp(GrassW, 0.f, 1.f) * 255.f),
		static_cast<uint8>(FMath::Clamp(SnowW, 0.f, 1.f) * 255.f),
		255);
}

UProceduralMeshComponent* FWorldTerrainBuilder::BuildTerrainMesh(ARoadBuilder* RB)
{
	UProceduralMeshComponent* Terrain = NewObject<UProceduralMeshComponent>(RB, TEXT("ExpandedTerrainMesh"));
	Terrain->SetupAttachment(RB->GetRootComponent());
	Terrain->SetMobility(EComponentMobility::Static);
	Terrain->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Terrain->SetCastShadow(true);

	const int32 NumVerts = (GridX + 1) * (GridY + 1);
	TArray<FVector> Verts;
	TArray<FVector> Normals;
	TArray<FVector2D> UVs;
	TArray<FColor> Colors;
	TArray<int32> Tris;
	Verts.Reserve(NumVerts);
	Normals.Init(FVector::UpVector, NumVerts);
	UVs.Reserve(NumVerts);
	Colors.Reserve(NumVerts);
	Tris.Reserve(GridX * GridY * 6);

	for (int32 iy = 0; iy <= GridY; ++iy)
	{
		const float V = static_cast<float>(iy) / GridY;
		const float Y = FMath::Lerp(WorldMinY, WorldMaxY, V);
		for (int32 ix = 0; ix <= GridX; ++ix)
		{
			const float U = static_cast<float>(ix) / GridX;
			const float X = FMath::Lerp(WorldMinX, WorldMaxX, U);
			const float H = SampleHeightMeters(X, Y);
			Verts.Add(FVector(X * 100.f, Y * 100.f, H * 100.f));
			UVs.Add(FVector2D(U * 20.f, V * 20.f));

			// 有限差分坡度用于顶点色岩壁/草地过渡
			const float Hx = SampleHeightMeters(X + 8.f, Y);
			const float Hy = SampleHeightMeters(X, Y + 8.f);
			const float Slope = FMath::Sqrt(FMath::Square((Hx - H) / 8.f) + FMath::Square((Hy - H) / 8.f));
			Colors.Add(ComputeTerrainColor(X, Y, H, Slope));
		}
	}

	auto Idx = [](int32 ix, int32 iy) { return iy * (GridX + 1) + ix; };
	for (int32 iy = 0; iy < GridY; ++iy)
	{
		for (int32 ix = 0; ix < GridX; ++ix)
		{
			const int32 A = Idx(ix, iy);
			const int32 B = Idx(ix + 1, iy);
			const int32 C = Idx(ix, iy + 1);
			const int32 D = Idx(ix + 1, iy + 1);
			// 正面朝 +Z
			Tris.Append({ A, C, B, B, C, D });
		}
	}

	// 计算平滑顶点法线
	Normals.Init(FVector::ZeroVector, NumVerts);
	for (int32 T = 0; T + 2 < Tris.Num(); T += 3)
	{
		const FVector P0 = Verts[Tris[T]];
		const FVector P1 = Verts[Tris[T + 1]];
		const FVector P2 = Verts[Tris[T + 2]];
		const FVector N = FVector::CrossProduct(P2 - P0, P1 - P0);
		Normals[Tris[T]] += N;
		Normals[Tris[T + 1]] += N;
		Normals[Tris[T + 2]] += N;
	}
	for (FVector& N : Normals)
	{
		N = N.GetSafeNormal();
		if (N.Z < 0.f) { N = -N; }
		if (N.IsNearlyZero()) { N = FVector::UpVector; }
	}

	Terrain->CreateMeshSection(0, Verts, Tris, Normals, UVs, Colors, TArray<FProcMeshTangent>(), false);
	if (UMaterialInterface* TerrainMat = KeMuSanAssets::MatTerrain())
	{
		UMaterialInstanceDynamic* Dyn = UMaterialInstanceDynamic::Create(TerrainMat, RB);
		Dyn->SetScalarParameterValue(FName("SnowTint"), 0.0f);
		Terrain->SetMaterial(0, Dyn);
		RB->RegisterWeatherMaterial(Dyn);
	}
	Terrain->RegisterComponent();
	return Terrain;
}

void FWorldTerrainBuilder::BuildRiverAndBridge(ARoadBuilder* RB)
{
	// 1. 南北奔流反光大江水面（PlaneMesh 边长为 1m，此处 170m × 2700m，Z = -1.25m）
	if (UMaterialInterface* WaterMat = KeMuSanAssets::MatWater())
	{
		RB->AddExternalPiece(RB->GetPlaneMesh(), FVector(RiverCenterX, 250.f, -1.25f),
			FVector(175.f, 2700.f, 1.f), FLinearColor(0.08f, 0.28f, 0.42f), FRotator::ZeroRotator, WaterMat);
	}

	// 2. 宏伟双塔斜拉跨江大桥（沿 Y=0，X=530m -> 1180m，无缝衔接东段主路）
	// 桥面沥青与实体支撑碰撞体
	RB->AddExternalRoadDeck(FVector2D(530.f, -6.5f), FVector2D(1185.f, 6.5f));
	// 桥梁黄色中线与双侧白边线
	for (float X = 540.f; X <= 1170.f; X += 10.f)
	{
		RB->AddExternalBox(FVector(X, 0.f, 0.072f), FVector(5.0f, 0.20f, 0.02f), FLinearColor(0.95f, 0.80f, 0.12f));
	}
	for (float Side : { -5.2f, 5.2f })
	{
		RB->AddExternalBox(FVector(857.5f, Side, 0.072f), FVector(655.f, 0.20f, 0.02f), FLinearColor(0.95f, 0.95f, 0.94f));
	}
	// 双侧防撞护栏与实心护栏碰撞（确保车辆在桥上不冲下河）
	for (float Side : { -6.3f, 6.3f })
	{
		RB->AddExternalBox(FVector(857.5f, Side, 0.65f), FVector(655.f, 0.45f, 1.15f), FLinearColor(0.76f, 0.78f, 0.82f));
		RB->AddExternalSolidBox(FVector(857.5f, Side, 0.65f), FVector(655.f, 0.45f, 1.15f), TEXT("CollisionObstacle"));
	}

	// 桥下高架墩柱
	for (float PX : { 715.f, 765.f, 845.f, 925.f, 975.f })
	{
		for (float PY : { -4.6f, 4.6f })
		{
			RB->AddExternalBox(FVector(PX, PY, -3.2f), FVector(2.8f, 1.6f, 6.0f), FLinearColor(0.58f, 0.60f, 0.64f));
		}
	}

	// 两座高耸白色门型斜拉桥主塔 (X=790, X=900) 与 48 根对称斜拉金属钢索
	UStaticMesh* TowerMesh = KeMuSanAssets::BridgeTower();
	UMaterialInterface* MetalMat = KeMuSanAssets::MatMetal();
	for (float TX : { 790.f, 900.f })
	{
		if (TowerMesh)
		{
			RB->AddExternalPiece(TowerMesh, FVector(TX, 0.f, 0.0f), FVector::OneVector,
				FLinearColor(0.96f, 0.97f, 0.99f), FRotator::ZeroRotator, nullptr);
		}
		for (float Dir : { -1.f, 1.f })
		{
			for (int32 k = 1; k <= 6; ++k)
			{
				const float DeckX = TX + Dir * (k * 16.5f);
				const float TowerZ = 18.0f + k * 3.0f;
				for (float Side : { -1.f, 1.f })
				{
					const FVector PTop(TX, Side * 5.6f, TowerZ);
					const FVector PBot(DeckX, Side * 6.0f, 0.8f);
					const FVector Mid = (PTop + PBot) * 0.5f;
					const FVector Diff = PBot - PTop;
					const float Len = Diff.Size();
					const FRotator Rot = Diff.Rotation();
					RB->AddExternalBox(Mid, FVector(Len, 0.14f, 0.14f), FLinearColor(0.76f, 0.80f, 0.86f), Rot);
				}
			}
		}
	}
}

void FWorldTerrainBuilder::BuildWetlandPark(ARoadBuilder* RB)
{
	// 西侧镜面生态湖泊（PlaneMesh 边长 1m -> 220m × 235m，避开原核心考道 X >= -40）
	if (UMaterialInterface* WaterMat = KeMuSanAssets::MatWater())
	{
		RB->AddExternalPiece(RB->GetPlaneMesh(), FVector(-205.f, 165.f, -0.58f),
			FVector(220.f, 235.f, 1.f), FLinearColor(0.08f, 0.30f, 0.40f), FRotator::ZeroRotator, WaterMat);
	}
	// 湖畔景观栈道与小木亭
	RB->AddExternalBox(FVector(-98.f, 165.f, 0.05f), FVector(5.f, 180.f, 0.14f), FLinearColor(0.56f, 0.44f, 0.32f));
	RB->AddExternalBox(FVector(-112.f, 165.f, 0.25f), FVector(12.f, 12.f, 0.35f), FLinearColor(0.48f, 0.36f, 0.24f));
	RB->AddExternalBox(FVector(-112.f, 165.f, 3.6f), FVector(13.f, 13.f, 0.45f), FLinearColor(0.62f, 0.24f, 0.16f));
	for (float dx : { -5.f, 5.f })
	{
		for (float dy : { -5.f, 5.f })
		{
			RB->AddExternalBox(FVector(-112.f + dx, 165.f + dy, 1.9f), FVector(0.45f, 0.45f, 3.3f), FLinearColor(0.55f, 0.20f, 0.14f));
		}
	}

	// 环湖真实 Alpha 松柏/阔叶林与 Poly Haven 扫描苔藓山石
	UStaticMesh* PineMesh = KeMuSanAssets::TreePine();
	UStaticMesh* BroadMesh = KeMuSanAssets::TreeBroadleafB();
	UStaticMesh* RockMesh = KeMuSanAssets::RockBoulder();
	FRandomStream Rng(4242);
	for (int32 i = 0; i < 68; ++i)
	{
		const float Angle = Rng.FRandRange(0.f, 2.f * PI);
		const float Rad = Rng.FRandRange(108.f, 165.f);
		const float PX = -205.f + FMath::Cos(Angle) * Rad;
		const float PY = 165.f + FMath::Sin(Angle) * Rad;
		if (PX > -76.f || PX < -365.f || PY < 18.f || PY > 315.f) { continue; }
		const float Sc = Rng.FRandRange(0.85f, 1.45f);
		UStaticMesh* TreeM = (i % 3 == 0 && BroadMesh) ? BroadMesh : PineMesh;
		if (TreeM)
		{
			RB->AddExternalPiece(TreeM, FVector(PX, PY, -0.22f), FVector(Sc),
				FLinearColor(0.92f, 0.96f, 0.92f),
				FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), nullptr);
		}
		if (RockMesh && i % 4 == 0)
		{
			RB->AddExternalPiece(RockMesh, FVector(PX + Rng.FRandRange(-8.f, 8.f), PY + Rng.FRandRange(-8.f, 8.f), -0.3f),
				FVector(Rng.FRandRange(1.0f, 2.2f)), FLinearColor(0.92f, 0.92f, 0.90f),
				FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), nullptr);
		}
	}
}

void FWorldTerrainBuilder::BuildOuterCityAndRingRoad(ARoadBuilder* RB)
{
	// 1. 4km 外环快速路网（带沥青与实体 RoadSupport，可从东段上桥环游整城）
	RB->AddExternalRoadDeck(FVector2D(1174.f, -420.f), FVector2D(1188.f, 686.f)); // 东岸滨江大道
	RB->AddExternalRoadDeck(FVector2D(-386.f, 674.f), FVector2D(1188.f, 686.f));  // 北外环大道
	RB->AddExternalRoadDeck(FVector2D(-386.f, -426.f), FVector2D(1188.f, -414.f));// 南外环大道
	RB->AddExternalRoadDeck(FVector2D(-386.f, -426.f), FVector2D(-374.f, 686.f)); // 西外环景观路

	UStaticMesh* CBDMesh = KeMuSanAssets::BuildingCBD();
	UStaticMesh* ResMesh = KeMuSanAssets::BuildingResidential();
	UStaticMesh* OffMesh = KeMuSanAssets::BuildingA();
	UStaticMesh* BrkMesh = KeMuSanAssets::BuildingB();
	FRandomStream Rng(9001);

	// 2. 北侧 CBD 玻璃幕墙摩天大楼群（天际线高达 60~128m，真实 2K PBR 玻璃幕墙与铝合金龙骨）
	if (CBDMesh)
	{
		for (float GX = -40.f; GX <= 680.f; GX += 46.f)
		{
			for (float GY = 515.f; GY <= 635.f; GY += 48.f)
			{
				if (Rng.FRand() > 0.78f) { continue; }
				const float W = Rng.FRandRange(22.f, 34.f);
				const float Dp = Rng.FRandRange(22.f, 32.f);
				const float H = Rng.FRandRange(54.f, 128.f);
				const float tv = Rng.FRandRange(0.84f, 1.06f);
				const FLinearColor Tint(tv * 0.94f, tv * 0.98f, tv * 1.04f);
				RB->AddExternalPiece(CBDMesh, FVector(GX, GY, -0.22f), FVector(W, Dp, H), Tint, FRotator(0.f, Rng.RandRange(0, 3) * 90.f, 0.f), nullptr);
				RB->AddExternalSolidBox(FVector(GX, GY, H * 0.5f), FVector(W * 0.9f, Dp * 0.9f, H), TEXT("CollisionObstacle"));
			}
		}
	}

	// 3. 南侧与东岸滨江新城（混搭现代平顶住宅、石材办公与红砖建筑 + 随机 90° 朝向，告别复制粘贴红顶房！）
	if (ResMesh)
	{
		auto PopulateRes = [&](float X1, float X2, float Y1, float Y2)
		{
			for (float GX = X1; GX <= X2; GX += 38.f)
			{
				for (float GY = Y1; GY <= Y2; GY += 36.f)
				{
					if (Rng.FRand() > 0.72f) { continue; }
					const float W = Rng.FRandRange(16.f, 25.f);
					const float Dp = Rng.FRandRange(14.f, 21.f);
					const float H = Rng.FRandRange(16.f, 38.f);
					const float tv = Rng.FRandRange(0.88f, 1.06f);
					const float Pick = Rng.FRand();
					UStaticMesh* BMesh = ResMesh;
					if (Pick < 0.25f && OffMesh) { BMesh = OffMesh; }
					else if (Pick < 0.44f && BrkMesh) { BMesh = BrkMesh; }
					else if (Pick > 0.88f && CBDMesh) { BMesh = CBDMesh; }
					RB->AddExternalPiece(BMesh, FVector(GX, GY, -0.22f), FVector(W, Dp, H), FLinearColor(tv, tv, tv), FRotator(0.f, Rng.RandRange(0, 3) * 90.f, 0.f), nullptr);
					RB->AddExternalSolidBox(FVector(GX, GY, H * 0.5f), FVector(W * 0.9f, Dp * 0.9f, H), TEXT("CollisionObstacle"));
				}
			}
		};
		PopulateRes(-180.f, 680.f, -360.f, -200.f);
		PopulateRes(965.f, 1140.f, -340.f, -55.f);
		PopulateRes(965.f, 1140.f, 65.f, 620.f);
	}
}

void FWorldTerrainBuilder::BuildMountainForest(ARoadBuilder* RB)
{
	UStaticMesh* PineMesh = KeMuSanAssets::TreePine();
	UStaticMesh* RockMesh = KeMuSanAssets::RockBoulder();
	if (!PineMesh) { return; }

	FRandomStream Rng(7788);
	int32 Placed = 0;
	for (int32 Attempt = 0; Attempt < 1200 && Placed < 260; ++Attempt)
	{
		const float X = Rng.FRandRange(-1050.f, 1850.f);
		const float Y = Rng.FRandRange(-950.f, 1450.f);
		if (X > -420.f && X < 1230.f && Y > -470.f && Y < 730.f) { continue; }
		const float H = SampleHeightMeters(X, Y);
		if (H < 3.0f || H > 95.f) { continue; }
		const float Sc = Rng.FRandRange(1.3f, 2.8f);
		RB->AddExternalPiece(PineMesh, FVector(X, Y, H - 0.8f), FVector(Sc),
			FLinearColor(0.92f, 0.95f, 0.92f),
			FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), nullptr);
		if (RockMesh && Placed % 5 == 0)
		{
			RB->AddExternalPiece(RockMesh, FVector(X + 6.f, Y - 5.f, H - 0.5f),
				FVector(Rng.FRandRange(2.2f, 5.2f)), FLinearColor(0.92f, 0.90f, 0.88f),
				FRotator(0.f, Rng.FRandRange(0.f, 360.f), 0.f), nullptr);
		}
		++Placed;
	}
}

void FWorldTerrainBuilder::BuildExpandedWorld(ARoadBuilder* RoadBuilder)
{
	if (!RoadBuilder) { return; }
	BuildTerrainMesh(RoadBuilder);
	BuildRiverAndBridge(RoadBuilder);
	BuildWetlandPark(RoadBuilder);
	BuildOuterCityAndRingRoad(RoadBuilder);
	BuildMountainForest(RoadBuilder);
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanWorld] Expanded 8.6km2 terrain, cable-stayed bridge, wetland park, CBD & 4km ring road built."));
}
