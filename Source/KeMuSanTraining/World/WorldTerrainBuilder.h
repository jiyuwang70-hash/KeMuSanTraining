// 8.6 km² 宏大立体地形、东侧大江双塔斜拉跨江大桥、西侧生态湖泊湿地公园、CBD 摩天楼群与 4km 外环快速路
#pragma once

#include "CoreMinimal.h"

class ARoadBuilder;
class UProceduralMeshComponent;

class FWorldTerrainBuilder
{
public:
	static void BuildExpandedWorld(ARoadBuilder* RoadBuilder);

private:
	static float SampleHeightMeters(float X, float Y);
	static FColor ComputeTerrainColor(float X, float Y, float H, float Slope);
	static UProceduralMeshComponent* BuildTerrainMesh(ARoadBuilder* RoadBuilder);
	static void BuildRiverAndBridge(ARoadBuilder* RoadBuilder);
	static void BuildWetlandPark(ARoadBuilder* RoadBuilder);
	static void BuildOuterCityAndRingRoad(ARoadBuilder* RoadBuilder);
	static void BuildMountainForest(ARoadBuilder* RoadBuilder);
};
