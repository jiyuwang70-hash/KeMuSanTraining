#include "VehicleDamageComponent.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "ProceduralMeshComponent.h"
#include "StaticMeshResources.h"
#include "VehicleVfxComponent.h"

void UVehicleDamageComponent::BeginPlay()
{
	Super::BeginPlay();
	RebuildPanels();
}

void UVehicleDamageComponent::UploadSection(UProceduralMeshComponent* Mesh, FDamageSection& S, bool bCreate)
{
	if (!Mesh || S.Vertices.IsEmpty() || S.Triangles.IsEmpty())
	{
		return;
	}

	// 线性时间面积加权面法线重算
	S.Normals.Init(FVector::ZeroVector, S.Vertices.Num());
	for (int32 T = 0; T + 2 < S.Triangles.Num(); T += 3)
	{
		const int32 A = S.Triangles[T];
		const int32 B = S.Triangles[T + 1];
		const int32 C = S.Triangles[T + 2];
		if (S.Vertices.IsValidIndex(A) && S.Vertices.IsValidIndex(B) && S.Vertices.IsValidIndex(C))
		{
			const FVector N = FVector::CrossProduct(S.Vertices[B] - S.Vertices[C], S.Vertices[A] - S.Vertices[C]);
			S.Normals[A] += N;
			S.Normals[B] += N;
			S.Normals[C] += N;
		}
	}

	TArray<FProcMeshTangent> Tangents;
	Tangents.Reserve(S.Vertices.Num());
	for (FVector& N : S.Normals)
	{
		N = N.GetSafeNormal();
		if (N.IsNearlyZero()) { N = FVector::UpVector; }
		const FVector Tangent = FVector::CrossProduct(FMath::Abs(N.Z) < 0.9f ? FVector::UpVector : FVector::RightVector, N).GetSafeNormal();
		Tangents.Add(FProcMeshTangent(Tangent, false));
	}

	if (bCreate)
	{
		Mesh->CreateMeshSection(S.SectionIndex, S.Vertices, S.Triangles, S.Normals, S.UV, TArray<FColor>(), Tangents, false);
	}
	else
	{
		Mesh->UpdateMeshSection(S.SectionIndex, S.Vertices, S.Normals, S.UV, TArray<FColor>(), Tangents);
	}
}

bool UVehicleDamageComponent::BuildFromStaticMesh(UStaticMeshComponent* Part, FDamagePanel& OutPanel)
{
	UStaticMesh* SM = Part->GetStaticMesh();
	if (!SM || !SM->bAllowCPUAccess)
	{
		return false;
	}
	const FStaticMeshRenderData* RenderData = SM->GetRenderData();
	if (!RenderData || RenderData->LODResources.Num() == 0)
	{
		return false;
	}

	const FStaticMeshLODResources& LOD = RenderData->LODResources[0];
	const FPositionVertexBuffer& PosBuf = LOD.VertexBuffers.PositionVertexBuffer;
	const FStaticMeshVertexBuffer& VertexBuf = LOD.VertexBuffers.StaticMeshVertexBuffer;
	const FRawStaticIndexBuffer& IndexBuf = LOD.IndexBuffer;
	if (PosBuf.GetNumVertices() == 0 || IndexBuf.GetNumIndices() == 0 || LOD.Sections.Num() == 0)
	{
		return false;
	}

	const FTransform RelXf = Part->GetRelativeTransform();
	FIndexArrayView Indices = IndexBuf.GetArrayView();

	for (int32 SecIdx = 0; SecIdx < LOD.Sections.Num(); ++SecIdx)
	{
		const FStaticMeshSection& SrcSec = LOD.Sections[SecIdx];
		if (SrcSec.NumTriangles == 0)
		{
			continue;
		}

		FDamageSection DstSec;
		DstSec.SectionIndex = SecIdx;
		TMap<uint32, int32> Remap;
		const uint32 FirstIdx = SrcSec.FirstIndex;
		const uint32 LastIdx = FirstIdx + SrcSec.NumTriangles * 3;
		if (LastIdx > static_cast<uint32>(Indices.Num()))
		{
			continue;
		}

		for (uint32 i = FirstIdx; i < LastIdx; ++i)
		{
			const uint32 OrigVertIdx = Indices[i];
			if (OrigVertIdx >= PosBuf.GetNumVertices())
			{
				continue;
			}
			int32* Found = Remap.Find(OrigVertIdx);
			if (Found)
			{
				DstSec.Triangles.Add(*Found);
			}
			else
			{
				const int32 NewIdx = DstSec.Vertices.Num();
				const FVector LocalPos = FVector(PosBuf.VertexPosition(OrigVertIdx));
				const FVector Transformed = RelXf.TransformPosition(LocalPos);
				DstSec.Vertices.Add(Transformed);
				DstSec.Original.Add(Transformed);
				if (VertexBuf.GetNumTexCoords() > 0)
				{
					const FVector2f UV = VertexBuf.GetVertexUV(OrigVertIdx, 0);
					DstSec.UV.Add(FVector2D(UV.X, UV.Y));
				}
				else
				{
					DstSec.UV.Add(FVector2D::ZeroVector);
				}
				Remap.Add(OrigVertIdx, NewIdx);
				DstSec.Triangles.Add(NewIdx);
			}
		}

		if (DstSec.Vertices.Num() > 0 && DstSec.Triangles.Num() >= 3)
		{
			// 依据原始 StaticMesh 顶点法线校验三角面绕序，保证凹陷计算与渲染正面朝外不出现黑面/背面剔除
			double AlignScore = 0.0;
			for (uint32 i = FirstIdx; i + 2 < LastIdx; i += 3)
			{
				const uint32 I0 = Indices[i];
				const uint32 I1 = Indices[i + 1];
				const uint32 I2 = Indices[i + 2];
				if (I0 >= PosBuf.GetNumVertices() || I1 >= PosBuf.GetNumVertices() || I2 >= PosBuf.GetNumVertices())
				{
					continue;
				}
				const FVector P0 = FVector(PosBuf.VertexPosition(I0));
				const FVector P1 = FVector(PosBuf.VertexPosition(I1));
				const FVector P2 = FVector(PosBuf.VertexPosition(I2));
				const FVector CalcN = FVector::CrossProduct(P1 - P2, P0 - P2);
				const FVector OrigN = FVector(VertexBuf.VertexTangentZ(I0));
				AlignScore += FVector::DotProduct(CalcN, OrigN);
			}
			if (AlignScore < 0.0)
			{
				for (int32 T = 0; T + 2 < DstSec.Triangles.Num(); T += 3)
				{
					Swap(DstSec.Triangles[T + 1], DstSec.Triangles[T + 2]);
				}
			}

			OutPanel.Mesh->SetMaterial(SecIdx, Part->GetMaterial(SrcSec.MaterialIndex));
			UploadSection(OutPanel.Mesh, DstSec, true);
			OutPanel.Sections.Add(MoveTemp(DstSec));
		}
	}

	return OutPanel.Sections.Num() > 0;
}

void UVehicleDamageComponent::BuildFromCubeFallback(UStaticMeshComponent* Part, FDamagePanel& OutPanel)
{
	OutPanel.Mesh->SetMaterial(0, Part->GetMaterial(0));
	const FTransform Transform = Part->GetRelativeTransform();
	FDamageSection S;
	S.SectionIndex = 0;

	// 六面独立法线细分立方体，确保局部撞击凹凸光照清晰可见
	const FVector Normals[] = {
		FVector(1, 0, 0), FVector(-1, 0, 0),
		FVector(0, 1, 0), FVector(0, -1, 0),
		FVector(0, 0, 1), FVector(0, 0, -1)
	};
	for (const FVector& N : Normals)
	{
		const FVector U = (N.X != 0.f) ? FVector(0, 1, 0) : FVector(1, 0, 0);
		const FVector V = FVector::CrossProduct(N, U);
		const int32 NU = FMath::Clamp(FMath::CeilToInt(Transform.TransformVector(U * 100.f).Size() / 18.f), 2, 32);
		const int32 NV = FMath::Clamp(FMath::CeilToInt(Transform.TransformVector(V * 100.f).Size() / 18.f), 2, 32);
		const int32 Base = S.Vertices.Num();
		for (int32 Y = 0; Y <= NV; ++Y)
		{
			for (int32 X = 0; X <= NU; ++X)
			{
				const FVector Pos = N * 50.f + U * (100.f * X / NU - 50.f) + V * (100.f * Y / NV - 50.f);
				const FVector WorldLocal = Transform.TransformPosition(Pos);
				S.Vertices.Add(WorldLocal);
				S.Original.Add(WorldLocal);
				S.UV.Add(FVector2D(static_cast<float>(X) / NU, static_cast<float>(Y) / NV));
			}
		}
		for (int32 Y = 0; Y < NV; ++Y)
		{
			for (int32 X = 0; X < NU; ++X)
			{
				const int32 A = Base + Y * (NU + 1) + X;
				const int32 B = A + 1;
				const int32 C = A + NU + 1;
				const int32 D = C + 1;
				S.Triangles.Append({ A, C, B, B, C, D });
			}
		}
	}

	UploadSection(OutPanel.Mesh, S, true);
	OutPanel.Sections.Add(MoveTemp(S));
}

void UVehicleDamageComponent::RebuildPanels()
{
	for (FDamagePanel& P : Panels)
	{
		if (P.Mesh)
		{
			P.Mesh->DestroyComponent();
		}
	}
	Panels.Empty();
	CachedMaxDent = 0.f;
	CachedDamagedVertices = 0;

	for (UStaticMeshComponent* C : Converted)
	{
		if (IsValid(C))
		{
			C->SetVisibility(!GetOwner()->Tags.Contains(TEXT("HeavyTruck")));
		}
	}
	Converted.Empty();

	TArray<UStaticMeshComponent*> Parts;
	GetOwner()->GetComponents(Parts);
	for (UStaticMeshComponent* Part : Parts)
	{
		if (!Part || Part->GetAttachParent() != GetOwner()->GetRootComponent() || !Part->IsVisible() || !Part->GetStaticMesh())
		{
			continue;
		}
		if (Part->ComponentHasTag(TEXT("WheelVisual")) || Part->ComponentHasTag(TEXT("NonDeformable")))
		{
			continue;
		}
		const FString Name = Part->GetName();
		if (Name.Contains(TEXT("Seat")) || Name.Contains(TEXT("Dashboard")) || Name.Contains(TEXT("Steering")) ||
			Name.Contains(TEXT("Mirror")) || Name.Contains(TEXT("Interior")) || Name.Contains(TEXT("Wheel")) ||
			Name.Contains(TEXT("Rim")) || Name.Contains(TEXT("RoofSign")))
		{
			continue;
		}

		const bool bIsDeformableTag = Part->ComponentHasTag(TEXT("DeformableBody"));
		const bool bIsLegacyCube = (Part->GetStaticMesh()->GetName() == TEXT("Cube"));
		if (!bIsDeformableTag && !bIsLegacyCube)
		{
			continue;
		}

		FDamagePanel Panel;
		Panel.Mesh = NewObject<UProceduralMeshComponent>(GetOwner());
		Panel.Mesh->SetupAttachment(GetOwner()->GetRootComponent());
		Panel.Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Panel.Mesh->ComponentTags.Add(TEXT("DeformedSurface"));
		Panel.Mesh->RegisterComponent();

		bool bBuilt = false;
		if (!bIsLegacyCube && Part->GetStaticMesh()->bAllowCPUAccess)
		{
			bBuilt = BuildFromStaticMesh(Part, Panel);
		}
		if (!bBuilt && bIsLegacyCube)
		{
			BuildFromCubeFallback(Part, Panel);
			bBuilt = Panel.Sections.Num() > 0;
		}

		if (bBuilt)
		{
			Panel.Mesh->SetVisibility(false);
			Converted.Add(Part);
			Panels.Add(MoveTemp(Panel));
		}
		else
		{
			Panel.Mesh->DestroyComponent();
		}
	}
	bUsingDeformedMesh = false;
	SyncSurfaceVisibility();
}

void UVehicleDamageComponent::SyncSurfaceVisibility()
{
	const bool bShowDeformed = bHostVisible && bUsingDeformedMesh && Panels.Num() > 0;
	const bool bShowOriginal = bHostVisible && !bShowDeformed;
	for (FDamagePanel& P : Panels)
	{
		if (P.Mesh)
		{
			P.Mesh->SetVisibility(bShowDeformed);
		}
	}
	for (UStaticMeshComponent* C : Converted)
	{
		if (IsValid(C))
		{
			C->SetVisibility(bShowOriginal);
		}
	}
}

void UVehicleDamageComponent::SetPanelsVisible(bool bVisible)
{
	bHostVisible = bVisible;
	SyncSurfaceVisibility();
}

void UVehicleDamageComponent::Impact(const FHitResult& Hit, const FVector& Impulse, float MassKg)
{
	const float DeltaV = Impulse.Size() / FMath::Max(1.f, MassKg) * 0.01f;
	if (DeltaV < 0.45f || !GetWorld() || GetWorld()->GetTimeSeconds() - LastImpactTime < 0.12f)
	{
		return;
	}
	LastImpactTime = GetWorld()->GetTimeSeconds();

	const FTransform Root = GetOwner()->GetActorTransform();
	const FVector Center = Root.InverseTransformPosition(Hit.ImpactPoint);
	const FVector Inward = Root.InverseTransformVectorNoScale(Impulse.GetSafeNormal());
	const float Depth = FMath::Clamp((DeltaV - 0.45f) * 7.f, 0.f, 40.f);
	const float Radius = FMath::Clamp(85.f + DeltaV * 8.f, 85.f, 180.f);

	bool bAnyDeformed = false;
	for (FDamagePanel& P : Panels)
	{
		if (!P.Mesh) { continue; }
		for (FDamageSection& S : P.Sections)
		{
			bool bChanged = false;
			for (int32 i = 0; i < S.Vertices.Num(); ++i)
			{
				const float R = FVector::Dist(S.Vertices[i], Center) / Radius;
				if (R >= 1.f) { continue; }
				const float Weight = FMath::Square(1.f - R * R);
				const float Fold = 1.f + 0.16f * FMath::Sin(S.Original[i].Y * 0.18f + S.Original[i].Z * 0.13f);
				FVector Offset = (S.Vertices[i] - S.Original[i]) + Inward * (Depth * Weight * Fold);
				Offset = Offset.GetClampedToMaxSize(60.f);
				S.Vertices[i] = S.Original[i] + Offset;
				bChanged = true;
			}
			if (bChanged)
			{
				bAnyDeformed = true;
				UploadSection(P.Mesh, S, false);
			}
		}
	}

	UpdateMetrics();
	if ((bAnyDeformed || CachedDamagedVertices > 0) && !bUsingDeformedMesh)
	{
		bUsingDeformedMesh = true;
		SyncSurfaceVisibility();
	}
	if (AActor* Owner = GetOwner())
	{
		if (UVehicleVfxComponent* Vfx = Owner->FindComponentByClass<UVehicleVfxComponent>())
		{
			Vfx->TriggerImpactVfx(Hit.ImpactPoint, Hit.ImpactNormal, DeltaV, FLinearColor(0.84f, 0.87f, 0.92f), false);
		}
	}
	UE_LOG(LogTemp, Log, TEXT("[KeMuSanDamage] impact delta_v_ms=%.3f dent_cm=%.2f vertices=%d"), DeltaV, MaxDentCm(), DamagedVertexCount());
}

void UVehicleDamageComponent::Repair()
{
	LastImpactTime = -1000.f;
	CachedMaxDent = 0.f;
	CachedDamagedVertices = 0;
	if (AActor* Owner = GetOwner())
	{
		if (UVehicleVfxComponent* Vfx = Owner->FindComponentByClass<UVehicleVfxComponent>())
		{
			Vfx->ClearAllVfx();
		}
	}

	for (FDamagePanel& P : Panels)
	{
		if (!P.Mesh) { continue; }
		for (FDamageSection& S : P.Sections)
		{
			bool bChanged = false;
			for (int32 i = 0; i < S.Vertices.Num(); ++i)
			{
				if (!S.Vertices[i].Equals(S.Original[i], 0.001f))
				{
					bChanged = true;
					break;
				}
			}
			if (bChanged)
			{
				S.Vertices = S.Original;
				UploadSection(P.Mesh, S, false);
			}
		}
	}
	bUsingDeformedMesh = false;
	SyncSurfaceVisibility();
}

void UVehicleDamageComponent::UpdateMetrics()
{
	CachedMaxDent = 0.f;
	CachedDamagedVertices = 0;
	for (const FDamagePanel& P : Panels)
	{
		for (const FDamageSection& S : P.Sections)
		{
			for (int32 i = 0; i < S.Vertices.Num(); ++i)
			{
				const float D2 = FVector::DistSquared(S.Vertices[i], S.Original[i]);
				CachedMaxDent = FMath::Max(CachedMaxDent, FMath::Sqrt(D2));
				if (D2 > 0.01f)
				{
					++CachedDamagedVertices;
				}
			}
		}
	}
}
