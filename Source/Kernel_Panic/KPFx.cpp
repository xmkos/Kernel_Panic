#include "KPFx.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"

AKPFx::AKPFx()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false; // only while it plays

	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
	RootComponent = Mesh;

	Arc = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Arc"));
	Arc->SetupAttachment(Mesh);
	Arc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Arc->SetCastShadow(false);
	Arc->SetVisibility(false);
}

void AKPFx::BuildArcMesh(float Radius, float ArcDegrees)
{
	constexpr int32 Steps = 32;
	constexpr float InnerEdge = 0.78f; // part of the radius

	TArray<FVector> Points;
	TArray<FVector2D> UVs;
	TArray<int32> Triangles;
	for (int32 i = 0; i <= Steps; ++i)
	{
		const float Along = (float)i / Steps;
		const FVector Direction = FRotator(0.f, ArcDegrees * (Along - 0.5f), 0.f).Vector();
		Points.Append({ Direction * Radius * InnerEdge, Direction * Radius });
		UVs.Append({ FVector2D(Along, 0.f), FVector2D(Along, 1.f) });
		if (i == Steps) break;
		const int32 First = i * 2;
		Triangles.Append({ First, First + 1, First + 3, First, First + 3, First + 2 });
	}
	Arc->CreateMeshSection_LinearColor(0, Points, Triangles, {}, UVs, TArray<FLinearColor>(), {}, false);
}
