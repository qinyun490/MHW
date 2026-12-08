#if WITH_EDITOR
#include "Hunter/HunterCharacter.h"
#include "Animation/AnimMontage.h"
#include "Animation/AnimSequence.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"

// Editor-only PIE fixture. The normal receiver decides direction, damage and reaction.
static FAutoConsoleCommandWithWorldAndArgs HitProbe(TEXT("MHW.PIE.HitReaction"), TEXT("Reaction and source: Down|Launch Front|Back|Left|Right"),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!World || World->WorldType != EWorldType::PIE || Args.Num() != 2) return;
        APlayerController* PC = World->GetFirstPlayerController();
        AHunterCharacter* P = PC ? Cast<AHunterCharacter>(PC->GetPawn()) : nullptr;
        if (!P) return;
        FVector D = P->GetActorForwardVector();
        if (Args[1] == TEXT("Back")) D *= -1;
        else if (Args[1] == TEXT("Left")) D = -P->GetActorRightVector();
        else if (Args[1] == TEXT("Right")) D = P->GetActorRightVector();
        else if (Args[1] != TEXT("Front")) return;
        FAttackHitRequest R;
        R.Hit = FHitResult(P,P->GetMesh(),P->GetActorLocation(),D);
        R.IncomingDamage = 1.f;
        R.DirectionToHitSource = D;
        R.BodyHitReaction = Args[0] == TEXT("Launch") ? EBodyHitReaction::Launch : EBodyHitReaction::Knockdown;
        const auto Result = P->EvaluateAttackHit(R);
        P->CommitAttackHit(R,Result);
    }));

// Builds an editor fixture montage from section, sequence, start, end, rate, next tuples.
// Original: edits the live hunter reactions in the organized animation library.
static FAutoConsoleCommand HitSections(TEXT("MHW.Editor.BuildHitMontage"),TEXT("Configure hunter hit reaction sections"),
    FConsoleCommandWithArgsDelegate::CreateLambda([](const TArray<FString>& Args)
    {
        if (Args.Num() < 7 || (Args.Num()-1)%6 != 0) return;
        FString MontageName = Args[0];
        const bool bOriginal = MontageName.RemoveFromStart(TEXT("Original:"));
        const FString Folder = bOriginal ? TEXT("/Game/BP/Hunter/动画/公共/受击/") : TEXT("/Game/BP/Hunter/受击/");
        const FString MontageFolder = bOriginal ? Folder + TEXT("蒙太奇/") : Folder;
        const FString SequenceFolder = bOriginal ? Folder + TEXT("动画序列/") : Folder;
        UAnimMontage* M = LoadObject<UAnimMontage>(nullptr,*(MontageFolder+MontageName));
        if (!M || M->SlotAnimTracks.Num()!=1) return;
        TArray<FAnimSegment> Segments;
        float Pos=0.f;
        for (int32 I=1; I<Args.Num(); I+=6)
        {
            auto* S=LoadObject<UAnimSequence>(nullptr,*(SequenceFolder+Args[I+1]));
            if (!S) return;
            FAnimSegment Seg;
            Seg.SetAnimReference(S,true);
            Seg.StartPos=Pos;
            Seg.AnimStartTime=FCString::Atof(*Args[I+2]);
            Seg.AnimEndTime=FCString::Atof(*Args[I+3]);
            Seg.AnimPlayRate=FCString::Atof(*Args[I+4]);
            if (Seg.AnimEndTime>S->GetPlayLength()+0.001f || Seg.AnimEndTime<=Seg.AnimStartTime || Seg.AnimPlayRate<=0) return;
            Pos+=Seg.GetLength();
            Segments.Add(Seg);
        }
        M->Modify();
        M->SlotAnimTracks[0].AnimTrack.AnimSegments=Segments;
        static_cast<UAnimCompositeBase*>(M)->SetCompositeLength(Pos);
        M->CompositeSections.Reset();
        for (int32 I=1; I<Args.Num(); I+=6)
            M->AddAnimCompositeSection(*Args[I],Segments[(I-1)/6].StartPos);
        for (int32 I=1; I<Args.Num(); I+=6)
            M->CompositeSections[(I-1)/6].NextSectionName=FName(*Args[I+5]);
        M->BlendIn.SetBlendTime(0.09f);
        M->BlendOut.SetBlendTime(0.15f);
        M->PostEditChange();
        M->MarkPackageDirty();
    }));
#endif
