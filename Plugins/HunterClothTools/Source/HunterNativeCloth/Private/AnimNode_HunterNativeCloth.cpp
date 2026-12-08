#include "AnimNode_HunterNativeCloth.h"
#include "Animation/AnimInstanceProxy.h"

namespace
{
FVector LimitCone(const FVector& Direction,const FVector& Axis,double Angle)
{
    const double Cos=FVector::DotProduct(Direction,Axis),Boundary=FMath::Cos(Angle);
    if(Cos>=Boundary)return Direction;
    FVector Side=(Direction-Axis*Cos).GetSafeNormal();
    if(Side.IsNearlyZero()){FVector Other;Axis.FindBestAxisVectors(Side,Other);}
    return Axis*Boundary+Side*FMath::Sin(Angle);
}
FVector PushOut(const FVector& P,const FVector& A,const FVector& B,double Radius,const FVector& Fallback)
{
    const FVector Q=FMath::ClosestPointOnSegment(P,A,B),D=P-Q;const double L=D.Size();
    return L<Radius?(L>1.e-7?D/L:Fallback.GetSafeNormal(1.e-8,FVector::UpVector))*(Radius-L):FVector::ZeroVector;
}
}
void FAnimNode_HunterNativeCloth::Initialize_AnyThread(const FAnimationInitializeContext& C)
{
    InputPose.Initialize(C);Ready=false;Remainder=0;Evaluations=Resets=0;
}
void FAnimNode_HunterNativeCloth::CacheBones_AnyThread(const FAnimationCacheBonesContext& C)
{
    InputPose.CacheBones(C);Ready=false;States.Reset();CapsuleBones.Reset();Parents.Reset();
    if(!Data)return;
    const FBoneContainer& Bones=C.AnimInstanceProxy->GetRequiredBones();
    for(int32 I=0;I<Bones.GetCompactPoseNumBones();++I)Parents.Add(Bones.GetParentBoneIndex(FCompactPoseBoneIndex(I)).GetInt());
    auto Index=[&](FName N){const int32 Mesh=Bones.GetReferenceSkeleton().FindBoneIndex(N);return Mesh==INDEX_NONE?INDEX_NONE:Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Mesh)).GetInt();};
    for(const auto& Chain:Data->Configuration.Chains)
    {
        FHunterChainState S;
        for(const auto& P:Chain.Nodes){const int32 I=Index(P.Bone);if(I==INDEX_NONE||Data->Configuration.ProtectedBones.Contains(P.Bone)){States.Reset();return;}S.Bones.Add(I);}
        S.Positions.SetNum(S.Bones.Num());S.Previous.SetNum(S.Bones.Num());States.Add(MoveTemp(S));
    }
    for(const auto& Cap:Data->Configuration.Capsules){const int32 A=Index(Cap.BoneA),B=Index(Cap.BoneB);if(A<0||B<0){States.Reset();return;}CapsuleBones.Add(FIntPoint(A,B));}
}
void FAnimNode_HunterNativeCloth::Update_AnyThread(const FAnimationUpdateContext& C)
{
    InputPose.Update(C);Delta=C.GetDeltaTime();
}
void FAnimNode_HunterNativeCloth::GatherDebugData(FNodeDebugData& D){D.AddDebugItem(D.GetNodeName(this));InputPose.GatherDebugData(D);}
void FAnimNode_HunterNativeCloth::Evaluate_AnyThread(FPoseContext& Output)
{
    InputPose.Evaluate(Output);
    if(!Data||States.Num()!=Data->Configuration.Chains.Num()||States.IsEmpty()||Parents.Num()!=Output.Pose.GetNumBones())return;
    const auto& Config=Data->Configuration;
    const FTransform Component=Output.AnimInstanceProxy->GetComponentTransform();
    TArray<FTransform> World,OriginalWorld;World.SetNum(Parents.Num());
    for(int32 I=0;I<Parents.Num();++I)World[I]=Output.Pose[FCompactPoseBoneIndex(I)]*(Parents[I]<0?Component:World[Parents[I]]);
    OriginalWorld=World;
    bool Reset=!Ready||Delta>.25f||FVector::DistSquared(Component.GetLocation(),LastComponentLocation)>FMath::Square(100.);
    LastComponentLocation=Component.GetLocation();
    if(Reset)
    {
        for(auto& S:States)for(int32 I=0;I<S.Bones.Num();++I)S.Positions[I]=S.Previous[I]=World[S.Bones[I]].GetLocation();
        Ready=true;Remainder=0;++Resets;
    }
    TArray<FVector> CapA,CapB;
    for(int32 I=0;I<CapsuleBones.Num();++I){CapA.Add(World[CapsuleBones[I].X].TransformPosition(Config.Capsules[I].OffsetA));CapB.Add(World[CapsuleBones[I].Y].TransformPosition(Config.Capsules[I].OffsetB));}
    auto Collide=[&](int32 G,int32 N,FVector& P,double Radius,int32 Filter)
    {
        for(int32 K:Config.Chains[G].CollisionIndices)
        {
            const auto& Cap=Config.Capsules[K];if((uint32(Filter)&uint32(Cap.Filter))==0)continue;
            P+=PushOut(P,CapA[K],CapB[K],Cap.Radius+Radius,World[States[G].Bones[N]].GetLocation()-(CapA[K]+CapB[K])*.5);
        }
        // A preview may retain metres of root motion inside the pose. The virtual
        // ground belongs to that animated root, not the mesh component's origin.
        if((Config.Chains[G].Flags&64)!=0)P.Z=FMath::Max(P.Z,OriginalWorld[0].GetLocation().Z+Radius);
    };
    const double Step=FMath::Clamp(double(Config.FixedStep),1./240.,1./30.);
    Remainder+=FMath::Clamp(double(Delta),0.,.1);const int32 Steps=FMath::Min(24,FMath::FloorToInt(Remainder/Step));Remainder-=Steps*Step;
    for(int32 Sub=0;Sub<Steps;++Sub)
    {
        for(int32 G=0;G<States.Num();++G)
        {
            auto& S=States[G];const auto& Def=Config.Chains[G];
            const double Retention=FMath::Pow(FMath::Clamp(1.-Def.Damping,0.,1.),Step*60.);
            const double Pull=1.-FMath::Pow(FMath::Clamp(1.-Def.Spring,0.,1.),Step*60.);
            S.Positions[0]=S.Previous[0]=World[S.Bones[0]].GetLocation();
            for(int32 I=1;I<S.Bones.Num();++I)
            {
                const FVector Old=S.Positions[I];S.Positions[I]+=(Old-S.Previous[I])*Retention+Def.Gravity*(Step*Step*Def.Nodes[I].GravityCoef);
                S.Positions[I]+=(World[S.Bones[I]].GetLocation()-S.Positions[I])*Pull;S.Previous[I]=Old;
            }
        }
        for(int32 Iter=0;Iter<FMath::Clamp(Config.Iterations,1,32);++Iter)
        {
            for(int32 G=0;G<States.Num();++G)
            {
                auto& S=States[G];const auto& Def=Config.Chains[G];
                S.Positions[0]=World[S.Bones[0]].GetLocation();
                for(int32 I=0;I+1<S.Bones.Num();++I)
                {
                    const FVector Rest=World[S.Bones[I+1]].GetLocation()-World[S.Bones[I]].GetLocation();const double Length=Rest.Size();
                    FVector DeltaPosition=S.Positions[I+1]-S.Positions[I];const double CurrentLength=DeltaPosition.Size();
                    if(CurrentLength>1.e-7)
                    {
                        const double ParentShare=I>0?FMath::Clamp(double(Def.StretchInteraction),0.,1.):0.;
                        const FVector Correction=DeltaPosition*((CurrentLength-Length)/CurrentLength);
                        S.Positions[I]+=Correction*ParentShare;S.Positions[I+1]-=Correction*(1.-ParentShare);
                    }
                    FVector Axis=World[S.Bones[I]].GetRotation().RotateVector(Def.Nodes[I].Axis).GetSafeNormal();
                    if(I>0)
                    {
                        const FVector R=World[S.Bones[I]].GetLocation()-World[S.Bones[I-1]].GetLocation();
                        Axis=FQuat::FindBetweenNormals(R.GetSafeNormal(),(S.Positions[I]-S.Positions[I-1]).GetSafeNormal()).RotateVector(Axis);
                    }
                    FVector Direction=(S.Positions[I+1]-S.Positions[I]).GetSafeNormal();if(Direction.IsNearlyZero())Direction=Rest.GetSafeNormal();
                    Direction=LimitCone(Direction,Axis,FMath::Clamp(double(Def.Nodes[I].Angle),0.,PI));
                    const FVector AngleCorrection=S.Positions[I]+Direction*Length-S.Positions[I+1];
                    const double ParentShare=I>0?FMath::Clamp(double(Def.AngleInteraction),0.,1.):0.;
                    S.Positions[I]-=AngleCorrection*ParentShare;S.Positions[I+1]+=AngleCorrection*(1.-ParentShare);
                    Collide(G,I+1,S.Positions[I+1],Def.Nodes[I+1].Radius,Def.Nodes[I+1].Filter);
                    // Test the segment midpoint as well as source node spheres to reduce tunnelling.
                    FVector Mid=(S.Positions[I]+S.Positions[I+1])*.5,Before=Mid;
                    Collide(G,I+1,Mid,(Def.Nodes[I].Radius+Def.Nodes[I+1].Radius)*.5,Def.Nodes[I+1].Filter);
                    const FVector Push=Mid-Before;if(I>0)S.Positions[I]+=Push;S.Positions[I+1]+=Push*(I>0?1.:2.);
                }
            }
            for(const auto& L:Config.Links)
            {
                FVector& A=States[L.ChainA].Positions[L.NodeA];FVector& B=States[L.ChainB].Positions[L.NodeB];
                FVector D=B-A;const double Length=D.Size(),Min=L.RestDistance*L.MinRatio,Max=L.RestDistance*L.MaxRatio;
                const double InvA=L.NodeA>0?1.:0.,InvB=L.NodeB>0?1.:0.;if(InvA+InvB==0)continue;
                if(Length>1.e-7)
                {
                    const double Want=FMath::Clamp(Length,Min,Max);const FVector Correction=D*((Length-Want)/Length/(InvA+InvB));
                    A+=Correction*InvA;B-=Correction*InvB;
                }
                if(L.Radius>0)
                {
                    FVector Mid=(A+B)*.5,Before=Mid;Collide(L.ChainA,L.NodeA,Mid,L.Radius,L.Filter);
                    const FVector Push=(Mid-Before)*(2./(InvA+InvB));A+=Push*InvA;B+=Push*InvB;
                }
            }
            // Source CollisionSelf (16) / CollisionGroup (256), without inventing
            // self-collision on the cape/skirt groups where those flags are absent.
            for(int32 G=0;G<States.Num();++G)for(int32 H=G;H<States.Num();++H)
            {
                const auto& ADef=Config.Chains[G];const auto& BDef=Config.Chains[H];
                if(G==H?!(ADef.Flags&16):(!(ADef.Flags&256)||!(BDef.Flags&256)||ADef.SourcePart!=BDef.SourcePart))continue;
                for(int32 I=1;I<States[G].Bones.Num();++I)for(int32 J=(G==H?I+2:1);J<States[H].Bones.Num();++J)
                {
                    if((uint32(ADef.Nodes[I].Filter)&uint32(BDef.Nodes[J].Filter))==0)continue;
                    FVector& A=States[G].Positions[I];FVector& B=States[H].Positions[J];
                    FVector D=B-A;double Length=D.Size(),Radius=ADef.Nodes[I].Radius+BDef.Nodes[J].Radius;
                    if(Length>1.e-7&&Length<Radius){D*=.5*(Radius-Length)/Length;A-=D;B+=D;}
                }
            }
            // Keep particles on the same fixed-length chain that the rotation-only
            // output can represent. Otherwise link/collision corrections can leave
            // a stretched particle chain which folds back into the body during FK.
            for(int32 G=0;G<States.Num();++G)
            {
                auto& S=States[G];const auto& Def=Config.Chains[G];
                S.Positions[0]=World[S.Bones[0]].GetLocation();
                for(int32 I=1;I<S.Bones.Num();++I)
                {
                    const FVector Rest=World[S.Bones[I]].GetLocation()-World[S.Bones[I-1]].GetLocation();
                    const double Length=Rest.Size();
                    for(int32 Projection=0;Projection<3;++Projection)
                    {
                        S.Positions[I]=S.Positions[I-1]+(S.Positions[I]-S.Positions[I-1]).GetSafeNormal(1.e-8,Rest.GetSafeNormal())*Length;
                        Collide(G,I,S.Positions[I],Def.Nodes[I].Radius,Def.Nodes[I].Filter);
                    }
                    S.Positions[I]=S.Positions[I-1]+(S.Positions[I]-S.Positions[I-1]).GetSafeNormal(1.e-8,Rest.GetSafeNormal())*Length;
                }
            }
        }
        // Initial penetration resolution is a constraint correction, not an impulse.
        if(Reset)for(auto& S:States)S.Previous=S.Positions;
    }
    // Convert the solved directions to rotations only. Original translations/scales
    // and every protected body bone are retained, so clothing cannot stretch the hunter.
    TMap<int32,FQuat> Rotations;
    for(int32 G=0;G<States.Num();++G)
    {
        const auto& S=States[G];
        for(int32 I=0;I+1<S.Bones.Num();++I)
        {
            const FVector Rest=OriginalWorld[S.Bones[I+1]].GetLocation()-OriginalWorld[S.Bones[I]].GetLocation();
            const FVector Solved=S.Positions[I+1]-S.Positions[I];
            Rotations.Add(S.Bones[I],(FQuat::FindBetweenNormals(Rest.GetSafeNormal(),Solved.GetSafeNormal())*OriginalWorld[S.Bones[I]].GetRotation()).GetNormalized());
        }
    }
    for(int32 I=0;I<Parents.Num();++I)
    {
        auto& Local=Output.Pose[FCompactPoseBoneIndex(I)];const FTransform& Parent=Parents[I]<0?Component:World[Parents[I]];
        if(const FQuat* Rotation=Rotations.Find(I))Local.SetRotation((Parent.GetRotation().Inverse()*(*Rotation)).GetNormalized());
        World[I]=Local*Parent;
    }
    MaxPenetration=MaxLengthError=MaxDisplacement=0;SimulatedNodes=0;++Evaluations;
    for(int32 G=0;G<States.Num();++G)
    {
        auto& S=States[G];const auto& Def=Config.Chains[G];SimulatedNodes+=S.Bones.Num();
        for(int32 I=1;I<S.Bones.Num();++I)
        {
            const FVector P=World[S.Bones[I]].GetLocation();
            MaxDisplacement=FMath::Max(MaxDisplacement,FVector::Dist(P,OriginalWorld[S.Bones[I]].GetLocation()));
            const double Rest=FVector::Dist(OriginalWorld[S.Bones[I]].GetLocation(),OriginalWorld[S.Bones[I-1]].GetLocation());
            MaxLengthError=FMath::Max(MaxLengthError,FMath::Abs(FVector::Dist(P,World[S.Bones[I-1]].GetLocation())-Rest));
            for(int32 K:Def.CollisionIndices)if((uint32(Def.Nodes[I].Filter)&uint32(Config.Capsules[K].Filter))!=0)
                MaxPenetration=FMath::Max(MaxPenetration,Config.Capsules[K].Radius+Def.Nodes[I].Radius-FVector::Dist(P,FMath::ClosestPointOnSegment(P,CapA[K],CapB[K])));
            // Reconcile numerical particles to the actual FK result without injecting velocity.
            const FVector Correction=P-S.Positions[I];S.Positions[I]=P;S.Previous[I]+=Correction;
        }
    }
}
