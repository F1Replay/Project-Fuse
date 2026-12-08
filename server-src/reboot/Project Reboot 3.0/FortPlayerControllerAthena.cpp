#include "FortPlayerControllerAthena.h"
#include "FortPlayerPawn.h"
#include "FortKismetLibrary.h"

#include "SoftObjectPtr.h"
#include "globals.h"
#include "GameplayStatics.h"
#include "hooking.h"
#include "FortAthenaMutator_GiveItemsAtGamePhaseStep.h"
#include "DataTableFunctionLibrary.h"
#include "AthenaResurrectionComponent.h"
#include "FortAthenaMutator_InventoryOverride.h"
#include "FortGadgetItemDefinition.h"
#include "gui.h"

void AFortPlayerControllerAthena::StartGhostModeHook(UObject* Context, FFrame* Stack, void* Ret)
{
	LOG_INFO(LogDev, __FUNCTION__);

	auto PlayerController = (AFortPlayerControllerAthena*)Context;

	UFortWorldItemDefinition* ItemProvidingGhostMode = nullptr;

	Stack->StepCompiledIn(&ItemProvidingGhostMode);

	if (!ItemProvidingGhostMode)
	{
		LOG_INFO(LogDev, "Null item!");
		return StartGhostModeOriginal(Context, Stack, Ret);
	}

	if (!PlayerController->HasAuthority()) // for real
		return StartGhostModeOriginal(Context, Stack, Ret);
	
	LOG_INFO(LogDev, "Attempting to give item {}", ItemProvidingGhostMode->IsValidLowLevel() ? ItemProvidingGhostMode->GetFullName() : "BadRead");

	auto GhostModeRepData = PlayerController->GetGhostModeRepData();

	if (GhostModeRepData->IsInGhostMode())
	{
		LOG_INFO(LogDev, "Player is already in ghost mode!");
		return StartGhostModeOriginal(Context, Stack, Ret);
	}

	auto WorldInventory = PlayerController->GetWorldInventory();
	
	if (!WorldInventory)
		return StartGhostModeOriginal(Context, Stack, Ret);

	auto PickaxeInstance = WorldInventory->GetPickaxeInstance();

	// LOG_INFO(LogDev, "PickaxeInstance: {}", __int64(PickaxeInstance));

	if (PickaxeInstance)
	{
		WorldInventory->RemoveItem(PickaxeInstance->GetItemEntry()->GetItemGuid(), nullptr, REMOVE_ALL_ITEMS, true);
		// WorldInventory->Update();
	}

	bool bShouldUpdate = false;
	auto NewAndModifiedInstances = WorldInventory->AddItem(ItemProvidingGhostMode, &bShouldUpdate, 1);
	auto GhostModeItemInstance = NewAndModifiedInstances.first[0];

	if (!GhostModeItemInstance)
		return StartGhostModeOriginal(Context, Stack, Ret);

	// if (bShouldUpdate)
	WorldInventory->Update();

	PlayerController->AddPickaxeToInventory();
	WorldInventory->Update();

	PlayerController->ServerExecuteInventoryItemHook(PlayerController, GhostModeItemInstance->GetItemEntry()->GetItemGuid());
	PlayerController->ClientEquipItem(GhostModeItemInstance->GetItemEntry()->GetItemGuid(), true);
	LOG_INFO(LogDev, "Finished!");

	return StartGhostModeOriginal(Context, Stack, Ret);
}

void AFortPlayerControllerAthena::EndGhostModeHook(AFortPlayerControllerAthena* PlayerController)
{
	// I believe there are a lot of other places we should remove it (go to XREFs of K2_RemoveItemFromPlayer on a version like 6.21, and there will be something checking ghost stuff).

	LOG_INFO(LogDev, __FUNCTION__);

	if (!PlayerController->HasAuthority()) // for real
		return EndGhostModeOriginal(PlayerController);

	auto WorldInventory = PlayerController->GetWorldInventory();

	if (!WorldInventory)
		return EndGhostModeOriginal(PlayerController);

	FGhostModeRepData* GhostModeRepData = PlayerController->GetGhostModeRepData();
	UFortWorldItemDefinition* GhostModeItemDef = GhostModeRepData->GetGhostModeItemDef();

	LOG_INFO(LogDev, "GhostModeItemDef: {}", GhostModeItemDef->IsValidLowLevel() ? GhostModeItemDef->GetFullName() : "BadRead");

	if (!GhostModeItemDef) // bro IDFK
	{
		GhostModeItemDef = FindObject<UFortWorldItemDefinition>("/Game/Athena/Items/Gameplay/SpookyMist/AGID_SpookyMist.AGID_SpookyMist");
	}

	if (!GhostModeItemDef)
		return EndGhostModeOriginal(PlayerController);

	auto GhostModeItemInstance = WorldInventory->FindItemInstance(GhostModeItemDef);

	LOG_INFO(LogDev, "GhostModeItemInstance: {}", GhostModeItemInstance->IsValidLowLevel() ? GhostModeItemInstance->GetFullName() : "BadRead");

	if (!GhostModeItemInstance)
		return EndGhostModeOriginal(PlayerController);

	auto PickaxeInstance = PlayerController->AddPickaxeToInventory();

	WorldInventory->ForceNetUpdate();
	PlayerController->ForceNetUpdate();

	bool bShouldUpdate = false;
	int Count = GhostModeItemInstance->GetItemEntry()->GetCount(); // 1
	bool bForceRemoval = true; // false
	WorldInventory->RemoveItem(GhostModeItemInstance->GetItemEntry()->GetItemGuid(), &bShouldUpdate, Count, bForceRemoval);

	// if (bShouldUpdate)
	WorldInventory->Update();

	if (PickaxeInstance)
	{
		PlayerController->ClientEquipItem(PickaxeInstance->GetItemEntry()->GetItemGuid(), true);
	}

	return EndGhostModeOriginal(PlayerController);
}

void AFortPlayerControllerAthena::ServerCreativeSetFlightSpeedIndexHook(UObject* Context, FFrame* Stack)
{
	int Index;
	Stack->StepCompiledIn(&Index);

	// LOG_INFO(LogDev, "Player {} wanting to change creative flight speed at index {}", Context->GetName(), Index);

	static auto WantedFlightSpeedChangedFn = FindObject<UFunction>("/Script/FortniteGame.FortPlayerControllerGameplay:OnRep_FlyingModifierIndex");

	if (!WantedFlightSpeedChangedFn)
	{
		return;
	}

	static auto FlyingModifierIndexOffset = Context->GetOffset("FlyingModifierIndex");
	Context->Get<int>(FlyingModifierIndexOffset) = Index;

	return Context->ProcessEvent(WantedFlightSpeedChangedFn);
}


void AFortPlayerControllerAthena::EnterAircraftHook(UObject* PC, AActor* Aircraft)
{
	auto PlayerController = Cast<AFortPlayerController>(Engine_Version < 424 ? PC : ((UActorComponent*)PC)->GetOwner());
	
	if (!PlayerController)
		return;

	// LOG_INFO(LogDev, "EnterAircraftHook");

	EnterAircraftOriginal(PC, Aircraft);

	// TODO Check if the player successfully got in the aircraft.

	auto WorldInventory = PlayerController->GetWorldInventory();

	if (!WorldInventory)
		return;

	std::vector<std::pair<FGuid, int>> GuidAndCountsToRemove;

	auto& InventoryList = WorldInventory->GetItemList();

	auto& ItemInstances = InventoryList.GetItemInstances();

	for (int i = 0; i < ItemInstances.Num(); ++i)
	{
		auto ItemEntry = ItemInstances.at(i)->GetItemEntry();
		auto ItemDefinition = Cast<UFortWorldItemDefinition>(ItemEntry->GetItemDefinition());

		if (!ItemDefinition)
			continue;

		if (!ItemDefinition->CanBeDropped())
			continue;

		GuidAndCountsToRemove.push_back({ ItemEntry->GetItemGuid(), ItemEntry->GetCount() });
	}

	for (auto& Pair : GuidAndCountsToRemove)
	{
		WorldInventory->RemoveItem(Pair.first, nullptr, Pair.second, true);
	}

	std::vector<std::pair<AFortAthenaMutator*, UFunction*>> FunctionsToCall;
	LoopMutators([&](AFortAthenaMutator* Mutator) { FunctionsToCall.push_back(std::make_pair(Mutator, Mutator->FindFunction("OnGamePhaseStepChanged"))); });

	auto HandleGiveItemsAtGamePhaseStepMutator = [&](AFortAthenaMutator* Mutator) {
		if (auto GiveItemsAtGamePhaseStepMutator = Cast<AFortAthenaMutator_GiveItemsAtGamePhaseStep>(Mutator))
		{
			auto PhaseToGive = GiveItemsAtGamePhaseStepMutator->GetPhaseToGiveItems();
			auto& ItemsToGive = GiveItemsAtGamePhaseStepMutator->GetItemsToGive();

			LOG_INFO(LogDev, "PhaseToGiveItems: {} ItemsToGive.Num(): {}", (int)PhaseToGive, ItemsToGive.Num());

			if (PhaseToGive <= 5) // Flying or lower
			{
				for (int j = 0; j < ItemsToGive.Num(); j++)
				{
					auto ItemToGive = ItemsToGive.AtPtr(j, FItemsToGive::GetStructSize());

					if (!ItemToGive->GetItemToDrop())
						continue;

					float Out2 = 0;

					if (!IsBadReadPtr(ItemToGive->GetNumberToGive().GetCurve().CurveTable, 8) && ItemToGive->GetNumberToGive().GetCurve().RowName.IsValid())
					{
						Out2 = UDataTableFunctionLibrary::EvaluateCurveTableRow(ItemToGive->GetNumberToGive().GetCurve().CurveTable, ItemToGive->GetNumberToGive().GetCurve().RowName, 0.f);
					}

					LOG_INFO(LogDev, "[{}] Out2: {} ItemToGive.ItemToDrop: {}", j, Out2, ItemToGive->GetItemToDrop()->IsValidLowLevel() ? ItemToGive->GetItemToDrop()->GetFullName() : "BadRead");

					if (!Out2) // ?
						continue;

					WorldInventory->AddItem(ItemToGive->GetItemToDrop(), nullptr, Out2);
				}
			}
		}
	};

	LoopMutators(HandleGiveItemsAtGamePhaseStepMutator);

	/* if (auto GGMutator = Cast<AFortAthenaMutator_GG>(Mutator))
	{
		auto& WeaponEntries = GGMutator->GetWeaponEntries();

		LOG_INFO(LogDev, "[{}] WeaponEntries.Num(): {}", i, WeaponEntries.Num());

		for (int j = 0; j < WeaponEntries.Num(); j++)
		{
			WorldInventory->AddItem(WeaponEntries.at(j).Weapon, nullptr, 1);
		}
	} */

	auto PlayerStateAthena = Cast<AFortPlayerStateAthena>(PlayerController->GetPlayerState());

	auto AddInventoryOverrideTeamLoadouts = [&](AFortAthenaMutator* Mutator)
	{
		if (auto InventoryOverride = Cast<AFortAthenaMutator_InventoryOverride>(Mutator))
		{
			auto TeamIndex = PlayerStateAthena->GetTeamIndex();
			auto LoadoutTeam = InventoryOverride->GetLoadoutTeamForTeamIndex(TeamIndex);

			if (LoadoutTeam.UpdateOverrideType == EAthenaInventorySpawnOverride::AircraftPhaseOnly)
			{
				auto LoadoutContainer = InventoryOverride->GetLoadoutContainerForTeamIndex(TeamIndex);

				for (int i = 0; i < LoadoutContainer.Loadout.Num(); ++i)
				{
					auto& ItemAndCount = LoadoutContainer.Loadout.at(i);
					WorldInventory->AddItem(ItemAndCount.GetItem(), nullptr, ItemAndCount.GetCount());
				}
			}
		}
	};

	LoopMutators(AddInventoryOverrideTeamLoadouts);

	WorldInventory->Update();
	
	// Should we equip the pickaxe for older builds here?

	if (Fortnite_Version < 2.5) // idk
	{
		/* auto PickaxeInstance = WorldInventory->GetPickaxeInstance();

		if (!PickaxeInstance)
			return;
				
		AFortPlayerController::ServerExecuteInventoryItemHook(PlayerController, PickaxeInstance->GetItemEntry()->GetItemGuid()); */
	}
}

void AFortPlayerControllerAthena::ServerRequestSeatChangeHook(AFortPlayerControllerAthena* PlayerController, int TargetSeatIndex)
{
	auto Pawn = Cast<AFortPlayerPawn>(PlayerController->GetPawn());
	
	if (!Pawn)
		return ServerRequestSeatChangeOriginal(PlayerController, TargetSeatIndex);

	auto Vehicle = Pawn->GetVehicle();

	if (!Vehicle)
		return ServerRequestSeatChangeOriginal(PlayerController, TargetSeatIndex);

	auto OldVehicleWeaponDefinition = Pawn->GetVehicleWeaponDefinition(Vehicle);
	
	LOG_INFO(LogDev, "OldVehicleWeaponDefinition: {}", OldVehicleWeaponDefinition ? OldVehicleWeaponDefinition->GetFullName() : "BadRead");

	if (!OldVehicleWeaponDefinition)
		return ServerRequestSeatChangeOriginal(PlayerController, TargetSeatIndex);

	auto WorldInventory = PlayerController->GetWorldInventory();

	if (!WorldInventory)
		return ServerRequestSeatChangeOriginal(PlayerController, TargetSeatIndex);

	auto OldVehicleWeaponInstance = WorldInventory->FindItemInstance(OldVehicleWeaponDefinition);

	if (OldVehicleWeaponInstance)
	{
		bool bShouldUpdate = false;
		WorldInventory->RemoveItem(OldVehicleWeaponInstance->GetItemEntry()->GetItemGuid(), &bShouldUpdate, OldVehicleWeaponInstance->GetItemEntry()->GetCount(), true);

		if (bShouldUpdate)
			WorldInventory->Update();
	}

	auto RequestingVehicleWeaponDefinition = Vehicle->GetVehicleWeaponForSeat(TargetSeatIndex);

	if (!RequestingVehicleWeaponDefinition)
	{
		auto PickaxeInstance = WorldInventory->GetPickaxeInstance();

		if (!PickaxeInstance)
			return ServerRequestSeatChangeOriginal(PlayerController, TargetSeatIndex);

		AFortPlayerController::ServerExecuteInventoryItemHook(PlayerController, PickaxeInstance->GetItemEntry()->GetItemGuid()); // Bad, we should equip the last weapon.
		return ServerRequestSeatChangeOriginal(PlayerController, TargetSeatIndex);
	}

	auto NewAndModifiedInstances = WorldInventory->AddItem(RequestingVehicleWeaponDefinition, nullptr);
	auto RequestedVehicleInstance = NewAndModifiedInstances.first[0];

	if (!RequestedVehicleInstance)
		return ServerRequestSeatChangeOriginal(PlayerController, TargetSeatIndex);

	WorldInventory->Update();

	auto RequestedVehicleWeapon = Pawn->EquipWeaponDefinition(RequestingVehicleWeaponDefinition, RequestedVehicleInstance->GetItemEntry()->GetItemGuid());

	return ServerRequestSeatChangeOriginal(PlayerController, TargetSeatIndex);
}

void AFortPlayerControllerAthena::ServerRestartPlayerHook(AFortPlayerControllerAthena* Controller)
{
	static auto FortPlayerControllerZoneDefault = FindObject<UClass>(L"/Script/FortniteGame.Default__FortPlayerControllerZone");
	static auto ServerRestartPlayerFn = FindObject<UFunction>(L"/Script/Engine.PlayerController.ServerRestartPlayer");
	static auto ZoneServerRestartPlayer = __int64(FortPlayerControllerZoneDefault->VFTable[GetFunctionIdxOrPtr(ServerRestartPlayerFn) / 8]);
	static void (*ZoneServerRestartPlayerOriginal)(AFortPlayerController*) = decltype(ZoneServerRestartPlayerOriginal)(__int64(ZoneServerRestartPlayer));
	
	// auto NAME_Spectating = UKismetStringLibrary::Conv_StringToName(L"NAME_Spectating");

	// LOG_INFO(LogDev, "ISplayerwaiting: {}", Controller->IsPlayerWaiting());

	// Controller->GetStateName() = NAME_Spectating;
	// Controller->SetPlayerIsWaiting(true);

	LOG_INFO(LogDev, "ServerRestartPlayerHook Call 0x{:x} returning with 0x{:x}!", ZoneServerRestartPlayer - __int64(_ReturnAddress()), __int64(ZoneServerRestartPlayerOriginal) - __int64(GetModuleHandleW(0)));
	return ZoneServerRestartPlayerOriginal(Controller);
}

void AFortPlayerControllerAthena::ServerGiveCreativeItemHook(AFortPlayerControllerAthena* Controller, FFortItemEntry CreativeItem)
{
	// Don't worry, the validate has a check if it is a creative enabled mode or not, but we need to add a volume check and permission check I think.

	auto CreativeItemPtr = &CreativeItem;
	auto ItemDefinition = CreativeItemPtr->GetItemDefinition();

	if (!ItemDefinition)
		return;

	bool bShouldUpdate = false;
	auto LoadedAmmo = -1; // CreativeItemPtr->GetLoadedAmmo()
	Controller->GetWorldInventory()->AddItem(ItemDefinition, &bShouldUpdate, CreativeItemPtr->GetCount(), LoadedAmmo, false);

	if (bShouldUpdate)
		Controller->GetWorldInventory()->Update(Controller);
}

void AFortPlayerControllerAthena::ServerTeleportToPlaygroundLobbyIslandHook(AFortPlayerControllerAthena* Controller)
{
	LOG_INFO(LogDev, "ServerTeleportToPlaygroundLobbyIslandHook!");

	auto Pawn = Controller->GetMyFortPawn();

	if (!Pawn)
		return;

	// TODO IsTeleportToCreativeHubAllowed

	static auto FortPlayerStartCreativeClass = FindObject<UClass>(L"/Script/FortniteGame.FortPlayerStartCreative");
	auto AllCreativePlayerStarts = UGameplayStatics::GetAllActorsOfClass(GetWorld(), FortPlayerStartCreativeClass);

	for (int i = 0; i < AllCreativePlayerStarts.Num(); ++i)
	{
		auto CurrentPlayerStart = AllCreativePlayerStarts.at(i);

		static auto PlayerStartTagsOffset = CurrentPlayerStart->GetOffset("PlayerStartTags");
		auto bHasSpawnTag = CurrentPlayerStart->Get<FGameplayTagContainer>(PlayerStartTagsOffset).Contains("Playground.LobbyIsland.Spawn");

		if (!bHasSpawnTag)
			continue;

		Pawn->TeleportTo(CurrentPlayerStart->GetActorLocation(), Pawn->GetActorRotation());
		break;
	}

	AllCreativePlayerStarts.Free();
}

void AFortPlayerControllerAthena::ServerAcknowledgePossessionHook(APlayerController* Controller, APawn* Pawn)
{
	LOG_INFO(LogDev, "ServerAcknowledgePossession!");
	static auto AcknowledgedPawnOffset = Controller->GetOffset("AcknowledgedPawn");

	const APawn* OldAcknowledgedPawn = Controller->Get<APawn*>(AcknowledgedPawnOffset);
	Controller->Get<APawn*>(AcknowledgedPawnOffset) = Pawn;

	auto ControllerAsFort = Cast<AFortPlayerController>(Controller);
	auto PawnAsFort = Cast<AFortPlayerPawn>(Pawn);
	auto PlayerStateAsFort = Cast<AFortPlayerState>(Pawn->GetPlayerState());

	if (!PawnAsFort)
		return;

	if (OldAcknowledgedPawn != PawnAsFort)
	{
		PawnAsFort->SetShield(StartingShield);
	}

	if (Globals::bNoMCP)
	{
		static auto CustomCharacterPartClass = FindObject<UClass>(L"/Script/FortniteGame.CustomCharacterPart");
		static auto backpackPart = LoadObject("/Game/Characters/CharacterParts/Backpacks/NoBackpack.NoBackpack", CustomCharacterPartClass);

		// PawnAsFort->ServerChoosePart(EFortCustomPartType::Backpack, backpackPart);

		return;
	}

	ControllerAsFort->ApplyCosmeticLoadout();

	// Retail never populated the cached loadout for this pawn, so the call above
	// has nothing to apply. Push the profile's equipped set explicitly.
	AFortPlayerControllerAthena::ApplyProfileCosmetics(ControllerAsFort, PawnAsFort);
}

void AFortPlayerControllerAthena::ServerPlaySquadQuickChatMessageHook(AFortPlayerControllerAthena* PlayerController, __int64 ChatEntry, __int64 SenderID)
{
	using UAthenaEmojiItemDefinition = UFortItemDefinition;

	auto PlayerStateAthena = Cast<AFortPlayerStateAthena>(PlayerController->GetPlayerState());

	if (!PlayerStateAthena)
		return;

	static auto IndexOffset = FindOffsetStruct("/Script/FortniteGame.AthenaQuickChatActiveEntry", "Index");
	auto Index = *(int8*)(__int64(ChatEntry) + IndexOffset);

	LOG_INFO(LogDev, "Index: {}", (int)Index);

	uint8 NewTeamMemberState = 0;

	switch (Index)
	{
	case 0:
		NewTeamMemberState = 8;
		break;
	case 1:
		NewTeamMemberState = 9;
		break;
	case 2:
		NewTeamMemberState = 11;
		break;
	case 3:
		NewTeamMemberState = 10;
		break;
	case 4:
		NewTeamMemberState = 12;
		break;
	case 5:
		NewTeamMemberState = 3;
		break;
	case 6:
		NewTeamMemberState = 4;
		break;
	case 7:
		NewTeamMemberState = 2;
		break;
	case 8:
		NewTeamMemberState = 5;
		break;
	case 9:
		NewTeamMemberState = 6;
		break;
	default:
		break;
	}

	NewTeamMemberState -= AmountToSubtractIndex;

	PlayerStateAthena->Get<uint8_t>("ReplicatedTeamMemberState") = NewTeamMemberState;
	PlayerStateAthena->Get<uint8_t>("TeamMemberState") = NewTeamMemberState; // pretty sure unneeded

	static auto EmojiComm = FindObject<UAthenaEmojiItemDefinition>(L"/Game/Athena/Items/Cosmetics/Dances/Emoji/Emoji_Comm.Emoji_Comm");
	PlayerController->ServerPlayEmoteItemHook(PlayerController, EmojiComm);

	static auto OnRep_ReplicatedTeamMemberStateFn = FindObject<UFunction>(L"/Script/FortniteGame.FortPlayerStateAthena.OnRep_ReplicatedTeamMemberState");
	PlayerStateAthena->ProcessEvent(OnRep_ReplicatedTeamMemberStateFn);
}

void AFortPlayerControllerAthena::GetPlayerViewPointHook(AFortPlayerControllerAthena* PlayerController, FVector& Location, FRotator& Rotation)
{
	// I don't know why but GetActorEyesViewPoint only works on some versions.
	/* static auto GetActorEyesViewPointFn = FindObject<UFunction>(L"/Script/Engine.Actor.GetActorEyesViewPoint");
	static auto GetActorEyesViewPointIndex = GetFunctionIdxOrPtr(GetActorEyesViewPointFn) / 8;

	void (*GetActorEyesViewPointOriginal)(AActor* Actor, FVector* OutLocation, FRotator* OutRotation) = decltype(GetActorEyesViewPointOriginal)(PlayerController->VFTable[GetActorEyesViewPointIndex]);
	return GetActorEyesViewPointOriginal(PlayerController, &Location, &Rotation); */

	if (auto MyFortPawn = PlayerController->GetMyFortPawn())
	{
		Location = MyFortPawn->GetActorLocation();
		Rotation = PlayerController->GetControlRotation();
		return;
	}

	return AFortPlayerControllerAthena::GetPlayerViewPointOriginal(PlayerController, Location, Rotation);
}

void AFortPlayerControllerAthena::ServerReadyToStartMatchHook(AFortPlayerControllerAthena* PlayerController)
{
	LOG_INFO(LogDev, "ServerReadyToStartMatch!");

	if (Fortnite_Version <= 2.5) // techinally we should do this at the end of OnReadyToStartMatch
	{
		static auto QuickBarsOffset = PlayerController->GetOffset("QuickBars", false);

		if (QuickBarsOffset != -1)
		{
			auto& QuickBars = PlayerController->Get<AActor*>(QuickBarsOffset);

			// LOG_INFO(LogDev, "QuickBarsOld: {}", __int64(QuickBars));

			if (QuickBars)
				return ServerReadyToStartMatchOriginal(PlayerController);

			static auto FortQuickBarsClass = FindObject<UClass>("/Script/FortniteGame.FortQuickBars");

			QuickBars = GetWorld()->SpawnActor<AActor>(FortQuickBarsClass);

			// LOG_INFO(LogDev, "QuickBarsNew: {}", __int64(QuickBars));

			if (!QuickBars)
				return ServerReadyToStartMatchOriginal(PlayerController);

			PlayerController->Get<AActor*>(QuickBarsOffset)->SetOwner(PlayerController);
		}
	}

	return ServerReadyToStartMatchOriginal(PlayerController);
}


void AFortPlayerControllerAthena::UpdateTrackedAttributesHook(AFortPlayerControllerAthena* PlayerController)
{
	LOG_INFO(LogDev, "UpdateTrackedAttributesHook Return: 0x{:x}", __int64(_ReturnAddress()) - __int64(GetModuleHandleW(0)));

	// IDK IF GADGET IS A PARAM OR WHAT

	auto PlayerState = Cast<AFortPlayerStateAthena>(PlayerController->GetPlayerState()); // really we only need zone

	if (!PlayerState)
		return;

	auto ASC = PlayerState->GetAbilitySystemComponent();

	if (!ASC)
		return;

	auto WorldInventory = PlayerController->GetWorldInventory();

	if (!WorldInventory)
		return;

	auto& ItemInstances = WorldInventory->GetItemList().GetItemInstances();

	std::vector<UFortItem*> ItemInstancesToRemove;

	for (int i = 0; i < ItemInstances.Num(); ++i)
	{
		auto ItemInstance = ItemInstances.at(i);
		auto GadgetItemDefinition = Cast<UFortGadgetItemDefinition>(ItemInstance->GetItemEntry()->GetItemDefinition());

		if (!GadgetItemDefinition)
			continue;

		if (!GadgetItemDefinition->ShouldDestroyGadgetWhenTrackedAttributesIsZero())
			continue;

		bool bIsTrackedAttributesZero = true;

		for (int i = 0; i < GadgetItemDefinition->GetTrackedAttributes().Num(); ++i)
		{
			auto& CurrentTrackedAttribute = GadgetItemDefinition->GetTrackedAttributes().at(i);

			int CurrentAttributeValue = -1;

			for (int i = 0; i < ASC->GetSpawnedAttributes().Num(); ++i)
			{
				auto CurrentSpawnedAttribute = ASC->GetSpawnedAttributes().at(i);

				if (CurrentSpawnedAttribute->IsA(CurrentTrackedAttribute.AttributeOwner))
				{
					auto PropertyOffset = CurrentSpawnedAttribute->GetOffset(CurrentTrackedAttribute.GetAttributePropertyName());

					if (PropertyOffset != -1)
					{
						if (CurrentSpawnedAttribute->GetPtr<FFortGameplayAttributeData>(PropertyOffset)->GetCurrentValue() > 0)
						{
							bIsTrackedAttributesZero = false;
							break; // hm
						}
					}
				}
			}
		}

		if (bIsTrackedAttributesZero)
		{
			ItemInstancesToRemove.push_back(ItemInstance);
		}
	}

	for (auto ItemInstanceToRemove : ItemInstancesToRemove)
	{
		auto GadgetItemDefinition = Cast<UFortGadgetItemDefinition>(ItemInstanceToRemove->GetItemEntry()->GetItemDefinition());

		WorldInventory->RemoveItem(ItemInstanceToRemove->GetItemEntry()->GetItemGuid(), nullptr, ItemInstanceToRemove->GetItemEntry()->GetCount(), true);

		static auto MulticastTriggerOnGadgetTrackedAttributeDestroyedFXFn = FindObject<UFunction>(L"/Script/FortniteGame.FortPlayerStateZone.MulticastTriggerOnGadgetTrackedAttributeDestroyedFX");
		PlayerState->ProcessEvent(MulticastTriggerOnGadgetTrackedAttributeDestroyedFXFn, &GadgetItemDefinition);
	}

	if (ItemInstancesToRemove.size() > 0)
		WorldInventory->Update();
}

void AFortPlayerControllerAthena::ServerClientIsReadyToRespawnHook(AFortPlayerControllerAthena* PlayerControllerAthena)
{
	AFortPlayerStateAthena* PlayerStateAthena = Cast<AFortPlayerStateAthena>(PlayerControllerAthena->GetPlayerState());
	AFortGameModeAthena* GameModeAthena = Cast<AFortGameModeAthena>(GetWorld()->GetGameMode());

	if (!PlayerStateAthena || !GameModeAthena)
		return;

	AFortGameStateAthena* GameStateAthena = Cast<AFortGameStateAthena>(GameModeAthena->GetGameState());
	if (!GameStateAthena) return;

	if (GameStateAthena->IsRespawningAllowed(PlayerStateAthena))
	{
		FFortRespawnData* RespawnData = PlayerStateAthena->GetRespawnData();

		if (RespawnData->IsServerReady() && RespawnData->IsRespawnDataAvailable())
		{
			const FVector& RespawnLocation = RespawnData->GetRespawnLocation();
			const FRotator& RespawnRotation = RespawnData->GetRespawnRotation();

			// RestartPlayer doesn't work, idk why
			static auto SpawnDefaultPawnAtTransformFn = FindObject<UFunction>(L"/Script/Engine.GameModeBase.SpawnDefaultPawnAtTransform");

			FTransform SpawnTransform{};
			SpawnTransform.Translation = RespawnLocation;
			SpawnTransform.Rotation = RespawnRotation.Quaternion();
			SpawnTransform.Scale3D = FVector(1, 1, 1);

			struct { AController* NewPlayer; FTransform SpawnTransform; APawn* ReturnValue; }
			AGameModeBase_SpawnDefaultPawnAtTransform_Params{ PlayerControllerAthena, SpawnTransform };

			GameModeAthena->ProcessEvent(SpawnDefaultPawnAtTransformFn, &AGameModeBase_SpawnDefaultPawnAtTransform_Params);

			AFortPlayerPawn* PlayerPawn = Cast<AFortPlayerPawn>(AGameModeBase_SpawnDefaultPawnAtTransform_Params.ReturnValue);

			if (!PlayerPawn)
				return;

			PlayerPawn->SetOwner(PlayerControllerAthena);

			PlayerControllerAthena->Possess(PlayerPawn);

			PlayerPawn->SetMaxHealth(100);
			PlayerPawn->SetHealth(100);
			PlayerPawn->SetMaxShield(100);
			PlayerPawn->SetShield(100);

			PlayerControllerAthena->RespawnPlayerAfterDeath(true);

			RespawnData->IsClientReady() = true;
		}
	}

	printf_s(__FUNCTION__"\n");
}

/*
	Profile driven cosmetics.

	The athena profile is the only place the equipped set actually lives, so the
	server reads the CosmeticLocker item straight out of the JSON the backend
	wrote and applies it to the pawn. Two config sources, in order:

	  1. cosmetics.json -> "profile": path to a live athena.json (read per spawn,
		 so equipping in the locker takes effect on the next possession)
	  2. cosmetics.json -> "fallback": { "Character": "AthenaCharacter:CID_...",
		 "Backpack": ..., "Pickaxe": ..., "Glider": ... }

	cosmetics.json lives next to the shipping exe (the process cwd).
*/

#include <json.hpp>
#include <fstream>
#include <filesystem>
#include <map>

namespace Cosmetics
{
	// Absolute directory of the running executable (Win64). The game can change
	// its working directory before we run, so never trust current_path() here.
	static std::string ExecutableDirectory()
	{
		wchar_t Buffer[MAX_PATH]{};
		DWORD Length = GetModuleFileNameW(nullptr, Buffer, MAX_PATH);

		std::wstring Path(Buffer, Length);
		auto Slash = Path.find_last_of(L"\\/");

		if (Slash != std::wstring::npos)
			Path = Path.substr(0, Slash);

		return std::string(Path.begin(), Path.end());
	}

	static std::string LogPath()
	{
		return (std::filesystem::path(ExecutableDirectory()) / "cosmetics.log").string();
	}

	static void Log(const std::string& Message)
	{
		std::ofstream File(LogPath(), std::ios::app);

		if (File.is_open())
			File << Message << '\n';
	}

	static std::string ConfigPath()
	{
		return (std::filesystem::path(ExecutableDirectory()) / "cosmetics.json").string();
	}

	// "items": [ "AthenaCharacter:CID_..." ] -> "AthenaCharacter:CID_..."
	static std::string FirstSlotItem(const nlohmann::json& Slot)
	{
		if (!Slot.is_object())
			return "";

		auto Items = Slot.find("items");

		if (Items == Slot.end() || !Items->is_array() || Items->empty())
			return "";

		const auto& First = (*Items)[0];

		return First.is_string() ? First.get<std::string>() : "";
	}

	static std::string EquippedFromProfile(const std::string& ProfilePath, const std::string& Category)
	{
		if (ProfilePath.empty())
			return "";

		std::ifstream File(ProfilePath);

		if (!File.is_open())
			return "";

		nlohmann::json Profile;

		try
		{
			File >> Profile;
		}
		catch (...)
		{
			return "";
		}

		auto Items = Profile.find("items");

		if (Items == Profile.end() || !Items->is_object())
			return "";

		for (auto& Item : Items->items())
		{
			const auto& Value = Item.value();

			if (!Value.is_object())
				continue;

			auto TemplateId = Value.find("templateId");

			if (TemplateId == Value.end() || !TemplateId->is_string())
				continue;

			if (TemplateId->get<std::string>() != "CosmeticLocker:cosmeticlocker_athena")
				continue;

			auto Attributes = Value.find("attributes");

			if (Attributes == Value.end() || !Attributes->is_object())
				continue;

			auto LockerData = Attributes->find("locker_slots_data");

			if (LockerData == Attributes->end() || !LockerData->is_object())
				continue;

			auto Slots = LockerData->find("slots");

			if (Slots == LockerData->end() || !Slots->is_object())
				continue;

			auto Slot = Slots->find(Category);

			if (Slot == Slots->end())
				continue;

			return FirstSlotItem(*Slot);
		}

		return "";
	}

	// "AthenaCharacter:CID_X" -> /Game/Athena/Items/Cosmetics/Characters/CID_X.CID_X
	static UObject* ResolveTemplate(const std::string& TemplateId)
	{
		auto Colon = TemplateId.find(':');

		if (Colon == std::string::npos)
			return nullptr;

		std::string Type = TemplateId.substr(0, Colon);
		std::string Id = TemplateId.substr(Colon + 1);

		if (Id.empty())
			return nullptr;

		static const std::map<std::string, std::string> Directories = {
			{ "AthenaCharacter",       "Characters" },
			{ "AthenaBackpack",        "Backpacks" },
			{ "AthenaPickaxe",         "Pickaxes" },
			{ "AthenaGlider",          "Gliders" },
			{ "AthenaDance",           "Dances" },
			{ "AthenaSkyDiveContrail", "Contrails" },
			{ "AthenaItemWrap",        "Wraps" },
			{ "AthenaLoadingScreen",   "LoadingScreens" },
			{ "AthenaMusicPack",       "MusicPacks" },
		};

		auto Directory = Directories.find(Type);

		if (Directory == Directories.end())
			return nullptr;

		std::string Path = "/Game/Athena/Items/Cosmetics/" + Directory->second + "/" + Id + "." + Id;

		auto Object = LoadObject<UObject>(Path);

		if (!Object)
			Object = FindObject<UObject>(Path);

		if (!Object)
			Log("resolve failed: " + Path);

		return Object;
	}
}

// 19.10 keeps an outfit's parts on the CID itself (BaseCharacterParts). Each
// part names its own slot through its AdditionalData object, so the data class
// decides the slot instead of trusting array order.
static int PartTypeFromPart(UObject* Part)
{
	static auto PartTypeOffset = FindOffsetStruct("/Script/FortniteGame.CustomCharacterPart", "CharacterPartType", false);

	if (PartTypeOffset > 0)
	{
		int Type = *(uint8_t*)(__int64(Part) + PartTypeOffset);

		if (Type >= 0 && Type < (int)EFortCustomPartType::NumTypes)
			return Type;
	}

	static auto AdditionalDataOffset = Part->GetOffset("AdditionalData", false);

	if (AdditionalDataOffset != -1)
	{
		auto AdditionalData = Part->Get<UObject*>(AdditionalDataOffset);

		if (AdditionalData && AdditionalData->ClassPrivate)
		{
			auto Name = AdditionalData->ClassPrivate->GetName();

			if (Name.find("Head") != std::string::npos) return (int)EFortCustomPartType::Head;
			if (Name.find("Body") != std::string::npos) return (int)EFortCustomPartType::Body;
			if (Name.find("Hat") != std::string::npos) return (int)EFortCustomPartType::Hat;
			if (Name.find("Backpack") != std::string::npos) return (int)EFortCustomPartType::Backpack;
			if (Name.find("Face") != std::string::npos) return (int)EFortCustomPartType::Face;
			if (Name.find("Charm") != std::string::npos) return (int)EFortCustomPartType::Charm;
		}
	}

	return -1;
}

static void StorePart(TArray<UObject*>& Parts, UObject* Part, int ForcedType, int FallbackIndex, const char* Tag)
{
	int Type = ForcedType >= 0 ? ForcedType : PartTypeFromPart(Part);

	if (Type < 0)
		Type = FallbackIndex;

	if (Type < 0 || Type >= (int)EFortCustomPartType::NumTypes)
	{
		Cosmetics::Log(std::string(Tag) + ": " + Part->GetFullName() + " has unhandled slot " + std::to_string(Type));
		return;
	}

	Parts.at(Type) = Part;
	Cosmetics::Log(std::string(Tag) + ": slot " + std::to_string(Type) + " = " + Part->GetFullName());
}

// The arrays hold soft pointers on some assets and hard pointers on others, so
// both layouts get a pass. Soft first, since item definitions reference parts
// through soft paths.
static int CollectPartsFromArray(UObject* Owner, int Offset, int ForcedType, const char* Tag, TArray<UObject*>& Parts)
{
	static auto CharacterPartClass = FindObject<UClass>("/Script/FortniteGame.CustomCharacterPart");

	auto& HardView = Owner->Get<TArray<UObject*>>(Offset);

	int Num = HardView.Num();

	Cosmetics::Log(std::string(Tag) + ": num=" + std::to_string(Num));

	if (Num <= 0)
		return 0;

	// Hard and soft pointer arrays both start with Data/Num/Max, so only the
	// element contents can tell them apart. Probe the first entry once.
	auto First = HardView.at(0);
	bool bHardLayout = First && First->IsValidLowLevel();

	Cosmetics::Log(std::string(Tag) + ": layout=" + (bHardLayout ? "hard" : "soft"));

	int Resolved = 0;

	if (bHardLayout)
	{
		for (int i = 0; i < Num; ++i)
		{
			auto Part = HardView.at(i);

			if (!Part || !Part->IsValidLowLevel())
				continue;

			StorePart(Parts, Part, ForcedType, i, Tag);
			++Resolved;
		}

		return Resolved;
	}

	auto& SoftView = Owner->Get<TArray<TSoftObjectPtr<UObject>>>(Offset);

	for (int i = 0; i < Num; ++i)
	{
		auto Part = SoftView.at(i).Get(CharacterPartClass, true);

		if (!Part)
			continue;

		StorePart(Parts, Part, ForcedType, i, Tag);
		++Resolved;
	}

	return Resolved;
}

// Server-side customization. The stock path applies one specialization at a
// time, so the body slot ends up empty whenever the last specialization only
// carries a head. Merge first, then push every slot and let the player state
// replicate the parts to the owning client.
static void ApplyCharacterPartsToPawn(AFortPlayerPawn* Pawn, UObject* Character, UObject* Backpack)
{
	if (!Pawn)
		return;

	auto PlayerState = Pawn->GetPlayerState();

	TArray<UObject*> Parts;

	for (int i = 0; i < (int)EFortCustomPartType::NumTypes; ++i)
		Parts.Add((UObject*)nullptr);

	int Found = 0;

	if (Character)
	{
		auto BasePartsOffset = Character->GetOffset("BaseCharacterParts", false);

		if (BasePartsOffset != -1)
			Found += CollectPartsFromArray(Character, BasePartsOffset, -1, "cid-base", Parts);

		if (!Found)
		{
			auto CharacterPartsOffset = Character->GetOffset("CharacterParts", false);

			if (CharacterPartsOffset != -1)
				Found += CollectPartsFromArray(Character, CharacterPartsOffset, -1, "cid-parts", Parts);
		}

		if (!Found)
		{
			auto HeroDefinitionOffset = Character->GetOffset("HeroDefinition", false);
			auto HeroDefinition = HeroDefinitionOffset != -1 ? Character->Get<UObject*>(HeroDefinitionOffset) : nullptr;

			if (HeroDefinition)
			{
				static auto SpecializationsOffset = HeroDefinition->GetOffset("Specializations", false);

				if (SpecializationsOffset != -1)
				{
					static auto HeroSpecializationClass = FindObject<UClass>("/Script/FortniteGame.FortHeroSpecialization");

					auto& Specializations = HeroDefinition->Get<TArray<TSoftObjectPtr<UObject>>>(SpecializationsOffset);

					Cosmetics::Log("hero specializations num=" + std::to_string(Specializations.Num()));

					for (int s = 0; s < Specializations.Num(); ++s)
					{
						auto Specialization = Specializations.at(s).Get(HeroSpecializationClass, true);

						if (!Specialization)
						{
							Cosmetics::Log("specialization " + std::to_string(s) + " failed to load");
							continue;
						}

						auto SpecPartsOffset = Specialization->GetOffset("CharacterParts", false);

						if (SpecPartsOffset != -1)
							Found += CollectPartsFromArray(Specialization, SpecPartsOffset, -1, "hero-spec", Parts);
					}
				}
			}
		}
	}

	if (Backpack)
	{
		auto BasePartsOffset = Backpack->GetOffset("BaseCharacterParts", false);

		if (BasePartsOffset != -1)
			CollectPartsFromArray(Backpack, BasePartsOffset, (int)EFortCustomPartType::Backpack, "backpack", Parts);
		else
		{
			auto CharacterPartsOffset = Backpack->GetOffset("CharacterParts", false);

			if (CharacterPartsOffset != -1)
				CollectPartsFromArray(Backpack, CharacterPartsOffset, (int)EFortCustomPartType::Backpack, "backpack", Parts);
		}
	}

	static auto CharacterPartClass = FindObject<UClass>("/Script/FortniteGame.CustomCharacterPart");

	if (!Parts.at((int)EFortCustomPartType::Head))
	{
		static auto DefaultHead = LoadObject("/Game/Characters/CharacterParts/Female/Medium/Heads/F_Med_Head1.F_Med_Head1", CharacterPartClass);
		Parts.at((int)EFortCustomPartType::Head) = DefaultHead;
	}

	if (!Parts.at((int)EFortCustomPartType::Body))
	{
		static auto DefaultBody = LoadObject("/Game/Characters/CharacterParts/Female/Medium/Bodies/F_Med_Soldier_01.F_Med_Soldier_01", CharacterPartClass);
		Parts.at((int)EFortCustomPartType::Body) = DefaultBody;

		Cosmetics::Log(std::string("body slot defaulted, loaded=") + (DefaultBody ? "1" : "0"));
	}

	if (!Parts.at((int)EFortCustomPartType::Backpack))
	{
		static auto NoBackpack = LoadObject("/Game/Characters/CharacterParts/Backpacks/NoBackpack.NoBackpack", CharacterPartClass);
		Parts.at((int)EFortCustomPartType::Backpack) = NoBackpack;
	}

	int Chosen = 0;

	for (int i = 0; i < (int)EFortCustomPartType::NumTypes; ++i)
	{
		auto Part = Parts.at(i);

		if (!Part)
			continue;

		Pawn->ServerChoosePart((EFortCustomPartType)i, Part);
		++Chosen;
	}

	if (PlayerState)
	{
		bool bSuccess = false;
		UFortKismetLibrary::ApplyCharacterCosmetics(GetWorld(), Parts, PlayerState, &bSuccess);

		// 19.10 returns false when the client has not preloaded the parts yet
		// (right after a match spawn), and then nothing reaches the player
		// state. Write the replicated array ourselves so the client still gets
		// OnRep_CharacterParts.
		if (!bSuccess)
		{
			// FindPropertyStruct returns the property itself, so offset 0 is a
			// valid answer here (Parts sits at 0 in CustomCharacterParts -
			// FindOffsetStruct's 0-means-missing contract broke this before).
			auto CharacterPartsProperty = PlayerState->GetProperty("CharacterParts", false);
			auto PartsProperty = FindPropertyStruct("/Script/FortniteGame.CustomCharacterParts", "Parts", false);

			if (CharacterPartsProperty && PartsProperty)
			{
				int CharacterPartsOffset = *(int*)(__int64(CharacterPartsProperty) + Offsets::Offset_Internal);
				int PartsOffset = *(int*)(__int64(PartsProperty) + Offsets::Offset_Internal);
				auto SlotParts = (UObject**)(__int64(PlayerState) + CharacterPartsOffset + PartsOffset);

				for (int i = 0; i < (int)EFortCustomPartType::NumTypes; ++i)
					SlotParts[i] = Parts.at(i);

				bSuccess = true;
				Cosmetics::Log("direct part write fallback used");
			}
			else
			{
				Cosmetics::Log(std::string("no character parts layout: prop=") + (CharacterPartsProperty ? "1" : "0")
					+ " parts=" + (PartsProperty ? "1" : "0"));
			}
		}

		// Rebuild the pawn from the player state (same call the bot
		// customization path uses) so the mesh actually swaps.
		static auto UpdateVisualizationFn = FindObject<UFunction>(L"/Script/FortniteGame.FortKismetLibrary.UpdatePlayerCustomCharacterPartsVisualization");

		if (UpdateVisualizationFn)
			PlayerState->ProcessEvent(UpdateVisualizationFn, &PlayerState);

		if (auto OnRepFn = FindObject<UFunction>("/Script/FortniteGame.FortPlayerState.OnRep_CharacterParts"))
			PlayerState->ProcessEvent(OnRepFn, nullptr);

		Cosmetics::Log("found " + std::to_string(Found) + ", pushed " + std::to_string(Chosen) + " parts, success=" + (bSuccess ? "1" : "0"));
	}

	Parts.Free();
}

void AFortPlayerControllerAthena::ApplyProfileCosmetics(AFortPlayerController* PlayerController, AFortPlayerPawn* Pawn)
{
	LOG_INFO(LogDev, "ApplyProfileCosmetics entered (pawn {})", Pawn ? Pawn->GetFullName() : std::string("null"));

	if (!Pawn)
		return;

	std::string ProfilePath;
	nlohmann::json Config;

	try
	{
		std::ifstream File(Cosmetics::ConfigPath());

		if (File.is_open())
		{
			File >> Config;

			if (Config.contains("profile") && Config["profile"].is_string())
				ProfilePath = Config["profile"].get<std::string>();
		}
	}
	catch (...)
	{
		// malformed cosmetics.json: fall through to the fallback block
	}

	auto Lookup = [&](const char* Category) -> std::string {
		auto FromProfile = Cosmetics::EquippedFromProfile(ProfilePath, Category);

		if (!FromProfile.empty())
			return FromProfile;

		if (Config.contains("fallback") && Config["fallback"].is_object())
		{
			auto Fallback = Config["fallback"].find(Category);

			if (Fallback != Config["fallback"].end() && Fallback->is_string())
				return Fallback->get<std::string>();
		}

		return "";
	};

	auto CharacterId = Lookup("Character");
	LOG_INFO(LogDev, "cosmetics character id: {} (profile {})", CharacterId, ProfilePath);
	auto Character = Cosmetics::ResolveTemplate(CharacterId);
	auto Backpack = Cosmetics::ResolveTemplate(Lookup("Backpack"));

	if (Character || Backpack)
	{
		ApplyCharacterPartsToPawn(Pawn, Character, Backpack);
	}
	else
	{
		Cosmetics::Log(std::string("nothing to apply (") + CharacterId + ")");
	}

	auto Pickaxe = Cosmetics::ResolveTemplate(Lookup("Pickaxe"));
	auto Glider = Cosmetics::ResolveTemplate(Lookup("Glider"));

	// Pawn/controller loadout: the client's variant and pickaxe pass reads this
	// and the game logs loudly when it is null.
	auto PawnLoadout = Pawn->GetCosmeticLoadout();

	if (PawnLoadout)
	{
		if (Character)
			PawnLoadout->GetCharacter() = Character;

		if (Backpack)
			PawnLoadout->GetBackpack() = Backpack;

		if (Pickaxe)
			PawnLoadout->GetPickaxe() = Pickaxe;

		if (Glider)
			PawnLoadout->GetGlider() = Glider;
	}

	auto ControllerLoadout = PlayerController ? PlayerController->GetCosmeticLoadout() : nullptr;

	if (ControllerLoadout)
	{
		if (Character)
			ControllerLoadout->GetCharacter() = Character;

		if (Backpack)
			ControllerLoadout->GetBackpack() = Backpack;

		if (Pickaxe)
			ControllerLoadout->GetPickaxe() = Pickaxe;

		if (Glider)
			ControllerLoadout->GetGlider() = Glider;
	}

	Cosmetics::Log(std::string("loadouts: pawn=") + (PawnLoadout ? "ok" : "null") + " pc=" + (ControllerLoadout ? "ok" : "null")
		+ " glider=" + (Glider ? Glider->GetFullName() : std::string("none")));

	// The world inventory is built before possession, so the default pickaxe is
	// already in it. Replace it with the profile's pickaxe and equip it.
	if (Pickaxe && PlayerController)
	{
		if (auto WorldInventory = PlayerController->GetWorldInventory())
		{
			if (auto ExistingPickaxe = WorldInventory->GetPickaxeInstance())
				WorldInventory->RemoveItem(ExistingPickaxe->GetItemEntry()->GetItemGuid(), nullptr, ExistingPickaxe->GetItemEntry()->GetCount(), true);

			auto NewPickaxe = PlayerController->AddPickaxeToInventory();

			WorldInventory->Update();

			if (NewPickaxe)
			{
				PlayerController->ServerExecuteInventoryItemHook(PlayerController, NewPickaxe->GetItemEntry()->GetItemGuid());
				Cosmetics::Log("pickaxe swapped: " + NewPickaxe->GetItemEntry()->GetItemDefinition()->GetFullName());
			}
			else
			{
				Cosmetics::Log("pickaxe swap failed (no inventory item)");
			}
		}
		else
		{
			Cosmetics::Log("pickaxe swap skipped (no world inventory)");
		}
	}

	if (PlayerController)
		PlayerController->ForceNetUpdate();

	if (auto PlayerState = Cast<AFortPlayerState>(Pawn->GetPlayerState()))
		PlayerState->ForceNetUpdate();

	Pawn->ForceNetUpdate();

	if (auto VariantFn = FindObject<UFunction>("/Script/FortniteGame.FortPlayerPawn.ApplyVariantsToCharacterParts"))
		Pawn->ProcessEvent(VariantFn, nullptr);

	Cosmetics::Log("applied: " + (Character ? Character->GetFullName() : std::string("none")));
	LOG_INFO(LogDev, "ApplyProfileCosmetics applied: {}", Character ? Character->GetFullName() : std::string("none"));
}