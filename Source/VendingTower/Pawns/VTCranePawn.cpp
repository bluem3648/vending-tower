#include "VTCranePawn.h"

#include "../Items/VTTower.h"
#include "../VTPlayerController.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/SpringArmComponent.h"
#include "Net/UnrealNetwork.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    FVector2D GetPlaceholderSize(EVTItemKind Kind)
    {
        switch (Kind)
        {
        case EVTItemKind::Snack: return FVector2D(70.0, 25.0);
        case EVTItemKind::PetBottle: return FVector2D(30.0, 80.0);
        case EVTItemKind::GlassBottle: return FVector2D(30.0, 75.0);
        default: return FVector2D(40.0, 50.0);
        }
    }
}

AVTCranePawn::AVTCranePawn()
{
    bReplicates = true;
    SetReplicateMovement(false);
    PrimaryActorTick.bCanEverTick = true;

    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("CraneRoot"));
    CraneMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CraneMesh"));
    CraneMesh->SetupAttachment(RootComponent);
    CraneMesh->SetCollisionProfileName(TEXT("NoCollision"));
    CraneMesh->SetRelativeLocation(FVector(0.0, 0.0, 100.0));
    CraneMesh->SetRelativeScale3D(FVector(0.25, 2.0, 0.15));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> BoxMesh(TEXT("/Engine/BasicShapes/Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder"));
    BoxPreviewMesh = BoxMesh.Object;
    CylinderPreviewMesh = CylinderMesh.Object;
    CraneMesh->SetStaticMesh(BoxPreviewMesh);

    HangingItem = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HangingItem"));
    HangingItem->SetupAttachment(RootComponent);
    HangingItem->SetCollisionProfileName(TEXT("NoCollision"));
    HangingItem->SetVisibility(false);

    SpringArm = CreateDefaultSubobject<USpringArmComponent>(TEXT("SpringArm"));
    SpringArm->SetupAttachment(RootComponent);
    SpringArm->SetRelativeLocation(FVector(0.0, 0.0, -130.0));
    SpringArm->SetRelativeRotation(FRotator(-22.0, 0.0, 0.0));
    SpringArm->TargetArmLength = 650.f;
    SpringArm->bDoCollisionTest = false;

    Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
    Camera->SetupAttachment(SpringArm, USpringArmComponent::SocketName);
}

void AVTCranePawn::BeginPlay()
{
    Super::BeginPlay();
    OnRep_Tower();
    OnRep_NextItemKind();
    if (HasAuthority() && !bCanDrop)
    {
        Reload();
    }
}

void AVTCranePawn::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
    GetWorldTimerManager().ClearTimer(ReloadTimer);
    Super::EndPlay(EndPlayReason);
}

void AVTCranePawn::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
    Super::SetupPlayerInputComponent(PlayerInputComponent);
    UEnhancedInputComponent* Input = Cast<UEnhancedInputComponent>(PlayerInputComponent);
    const AVTPlayerController* PC = Cast<AVTPlayerController>(GetController());
    if (Input && PC && PC->DropAction)
    {
        Input->BindAction(PC->DropAction, ETriggerEvent::Started, this, &AVTCranePawn::Drop);
    }
}

void AVTCranePawn::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AVTCranePawn, Tower);
    DOREPLIFETIME(AVTCranePawn, NextItemKind);
    DOREPLIFETIME(AVTCranePawn, bCanDrop);
}

void AVTCranePawn::SetTower(AVTTower* NewTower)
{
    if (!HasAuthority() || Tower == NewTower)
    {
        return;
    }

    GetWorldTimerManager().ClearTimer(ReloadTimer);
    Tower = NewTower;
    bCanDrop = false;
    OnRep_Tower();
    if (HasActorBegunPlay())
    {
        Reload();
    }
    ForceNetUpdate();
}

bool AVTCranePawn::HasOwnedTower() const
{
    const AVTPlayerController* PC = Cast<AVTPlayerController>(GetController());
    return PC && PC->GetPawn() == this && IsValid(Tower) && Tower->GetOwner() == PC;
}

bool AVTCranePawn::IsStacking() const
{
    const AVTPlayerController* PC = Cast<AVTPlayerController>(GetController());
    return PC && PC->GetPawn() == this && PC->GetGameplayPhase() == EVTPhase::Stack;
}

void AVTCranePawn::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    // Deferred spawn may finish before the controller possesses this pawn.
    if (HasAuthority() && !bCanDrop && !GetWorldTimerManager().IsTimerActive(ReloadTimer))
    {
        Reload();
    }
    UpdateCranePosition();
    UpdatePreviewVisibility();

    const AGameStateBase* GameState = GetWorld()->GetGameState();
    const double Now = GameState ? GameState->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const double Period = FMath::Max(0.01, static_cast<double>(SwingPeriod));
    SwingOffset = FMath::Max(0.f, SwingAmplitude) * FMath::Sin(2.0 * PI * FMath::Fmod(Now, Period) / Period);
    HangingItem->SetRelativeLocation(FVector(0.0, SwingOffset, PreviewHeightOffset));
}

void AVTCranePawn::UpdateCranePosition()
{
    if (IsValid(Tower))
    {
        FVector Position = Tower->GetActorLocation();
        Position.Z = Tower->GetTopZ() + CraneClearance;
        SetActorLocationAndRotation(Position, FRotator::ZeroRotator);
    }
}

void AVTCranePawn::OnRep_Tower()
{
    UpdateCranePosition();
    UpdatePreviewVisibility();
}

void AVTCranePawn::UpdatePreviewVisibility()
{
    const bool bHasTower = IsValid(Tower);
    CraneMesh->SetVisibility(bHasTower);
    HangingItem->SetVisibility(bHasTower && bCanDrop);
}

void AVTCranePawn::OnRep_NextItemKind()
{
    const FName RowName(*StaticEnum<EVTItemKind>()->GetNameStringByValue(static_cast<int64>(NextItemKind)));
    const FVTItemType* Row = ItemTypes
        ? ItemTypes->FindRow<FVTItemType>(RowName, TEXT("Crane preview"), false) : nullptr;
    if (Row && Row->Mesh)
    {
        HangingItem->SetStaticMesh(Row->Mesh);
        HangingItem->SetRelativeScale3D(FVector::OneVector);
        PreviewHeightOffset = 0.f;
    }
    else
    {
        const FVector2D Size = Row ? FVector2D(Row->Width, Row->Height) : GetPlaceholderSize(NextItemKind);
        HangingItem->SetStaticMesh(NextItemKind == EVTItemKind::Snack ? BoxPreviewMesh : CylinderPreviewMesh);
        HangingItem->SetRelativeScale3D(FVector(Size.X / 100.0, Size.X / 100.0, Size.Y / 100.0));
        PreviewHeightOffset = Size.Y * 0.5;
    }
    HangingItem->SetRelativeLocation(FVector(0.0, SwingOffset, PreviewHeightOffset));
}

void AVTCranePawn::OnRep_CanDrop()
{
    UpdatePreviewVisibility();
}

void AVTCranePawn::Drop()
{
    if (IsStacking() && IsValid(Tower) && bCanDrop)
    {
        Server_Drop(SwingOffset);
    }
}

void AVTCranePawn::Server_Drop_Implementation(float Offset)
{
    if (!HasAuthority() || !IsStacking() || !HasOwnedTower() || !bCanDrop || !FMath::IsFinite(Offset))
    {
        return;
    }

    const float Amplitude = FMath::Max(0.f, SwingAmplitude);
    const float DropOffset = FMath::Clamp(Offset, -Amplitude, Amplitude);
    const float DropFromZ = Tower->GetTopZ() + CraneClearance;
    bCanDrop = false;
    OnRep_CanDrop();
    GetWorldTimerManager().SetTimer(ReloadTimer, this, &AVTCranePawn::Reload, FMath::Max(0.01f, ReloadDelay), false);
    ForceNetUpdate();

    Tower->AddItem(NextItemKind, DropOffset, DropFromZ);
}

void AVTCranePawn::Reload()
{
    if (!HasAuthority() || !HasOwnedTower())
    {
        return;
    }

    NextItemKind = Tower->RollNextItemKind();
    bCanDrop = true;
    OnRep_NextItemKind();
    OnRep_CanDrop();
    ForceNetUpdate();
}
