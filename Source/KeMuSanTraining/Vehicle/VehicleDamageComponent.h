// 碰撞驱动的永久局部塑性凹陷组件（支持真 3D 曲面静态网格提取 + 程序化立方体兼容回退）
//
// 算法设计参考与致谢：
//   Mesh Deformation Toolkit (MIT License)
//   https://github.com/normalvector/ue4_mesh_deformation_toolkit
// 独立编写：基于真实 Chaos 碰撞冲量驱动多 Section 程序化网格顶点形变并线性时间重算面积加权法线。
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "VehicleDamageComponent.generated.h"

class UProceduralMeshComponent;
class UStaticMeshComponent;

struct FDamageSection
{
	int32 SectionIndex = 0;
	TArray<FVector> Original;
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<int32> Triangles;
	TArray<FVector2D> UV;
};

struct FDamagePanel
{
	UProceduralMeshComponent* Mesh = nullptr;
	TArray<FDamageSection> Sections;
};

UCLASS()
class KEMUSANTRAINING_API UVehicleDamageComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	virtual void BeginPlay() override;
	void RebuildPanels();
	void SetPanelsVisible(bool bVisible);
	void Impact(const FHitResult& Hit, const FVector& Impulse, float MassKg);
	void Repair();
	float MaxDentCm() const { return CachedMaxDent; }
	int32 DamagedVertexCount() const { return CachedDamagedVertices; }

private:
	TArray<FDamagePanel> Panels;
	TSet<UStaticMeshComponent*> Converted;
	float LastImpactTime = -1000.f;
	float CachedMaxDent = 0.f;
	int32 CachedDamagedVertices = 0;
	bool bUsingDeformedMesh = false;
	bool bHostVisible = true;

	void SyncSurfaceVisibility();
	void UpdateMetrics();
	void UploadSection(UProceduralMeshComponent* Mesh, FDamageSection& Section, bool bCreate);
	bool BuildFromStaticMesh(UStaticMeshComponent* Part, FDamagePanel& OutPanel);
	void BuildFromCubeFallback(UStaticMeshComponent* Part, FDamagePanel& OutPanel);
};
