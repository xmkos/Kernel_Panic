#include "KPFx.h"
#include "Components/StaticMeshComponent.h"
#include "ProceduralMeshComponent.h"

AKPFx::AKPFx()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false; // only while playing
	Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = Mesh;
	Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Mesh->SetGenerateOverlapEvents(false);
	Mesh->SetCastShadow(false);
	Arc = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Arc"));
	Arc->SetupAttachment(Mesh);
	Arc->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Arc->SetCastShadow(false);
	Arc->SetVisibility(false);
}
