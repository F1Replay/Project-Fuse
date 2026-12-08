#include "FortPlayerController.h"

#include <chrono>
#include <fstream>
#include <map>
#include <string>

#include "Rotator.h"
#include "BuildingSMActor.h"
#include "FortGameModeAthena.h"

#include "FortPlayerState.h"
#include "BuildingWeapons.h"

#include "ActorComponent.h"
#include "FortPlayerStateAthena.h"
#include "globals.h"
#include "FortPlayerControllerAthena.h"
#include "BuildingContainer.h"
#include "FortLootPackage.h"
#include "FortPickup.h"
#include "FortPlayerPawn.h"
#include <memcury.h>
#include "KismetStringLibrary.h"
#include "FortGadgetItemDefinition.h"
#include "FortAbilitySet.h"
#include "vendingmachine.h"
#include "KismetSystemLibrary.h"
#include "gui.h"
#include "FortAthenaMutator_InventoryOverride.h"
#include "FortAthenaMutator_TDM.h"

void AFortPlayerController::ClientReportDamagedResourceBuilding(ABuildingSMActor* BuildingSMActor, EFortResourceType PotentialResourceType, int PotentialResourceCount, bool bDestroyed, bool bJustHitWeakspot)
{
	static auto fn = FindObject<UFunction>(L"/Script/FortniteGame.FortPlayerController.ClientReportDamagedResourceBuilding");

	struct { ABuildingSMActor* BuildingSMActor; EFortResourceType PotentialResourceType; int PotentialResourceCount; bool bDestroyed; bool bJustHitWeakspot; }
	AFortPlayerController_ClientReportDamagedResourceBuilding_Params{BuildingSMActor, PotentialResourceType, PotentialResourceCount, bDestroyed, bJustHitWeakspot};

	this->ProcessEvent(fn, &AFortPlayerController_ClientReportDamagedResourceBuilding_Params);
}

void AFortPlayerController::ClientEquipItem(const FGuid& ItemGuid, bool bForceExecution)
{
	static auto ClientEquipItemFn = FindObject<UFunction>(L"/Script/FortniteGame.FortPlayerControllerAthena.ClientEquipItem") 
		? FindObject<UFunction>(L"/Script/FortniteGame.FortPlayerControllerAthena.ClientEquipItem") 
		: FindObject<UFunction>(L"/Script/FortniteGame.FortPlayerController.ClientEquipItem");

	if (ClientEquipItemFn)
	{
		struct
		{
			FGuid                                       ItemGuid;                                                 // (ConstParm, Parm, ZeroConstructor, ReferenceParm, IsPlainOldData, NoDestructor, HasGetValueTypeHash, NativeAccessSpecifierPublic)
			bool                                               bForceExecution;                                          // (Parm, ZeroConstructor, IsPlainOldData, NoDestructor, HasGetValueTypeHash, NativeAccessSpecifierPublic)
		} AFortPlayerController_ClientEquipItem_Params{ ItemGuid, bForceExecution };

		this->ProcessEvent(ClientEquipItemFn, &AFortPlayerController_ClientEquipItem_Params);
	}
}

void AFortPlayerController::ClientForceCancelBuildingTool()
{
	static auto ClientForceCancelBuildingToolFn = FindObject<UFunction>(L"/Script/FortniteGame.FortPlayerController.ClientForceCancelBuildingTool");

	if (ClientForceCancelBuildingToolFn)
		this->ProcessEvent(ClientForceCancelBuildingToolFn);
}

bool AFortPlayerController::DoesBuildFree()
{
	if (Globals::bInfiniteMaterials)
		return true;

	static auto bBuildFreeOffset = GetOffset("bBuildFree");
	static auto bBuildFreeFieldMask = GetFieldMask(GetProperty("bBuildFree"));
	return ReadBitfieldValue(bBuildFreeOffset, bBuildFreeFieldMask);
}

void AFortPlayerController::DropAllItems(const std::vector<UFortItemDefinition*>& IgnoreItemDefs, bool bIgnoreSecondaryQuickbar, bool bRemoveIfNotDroppable, bool RemovePickaxe)
{
	auto Pawn = this->GetMyFortPawn();

	if (!Pawn)
		return;

	auto WorldInventory = this->GetWorldInventory();

	if (!WorldInventory)
		return;

	auto& ItemInstances = WorldInventory->GetItemList().GetItemInstances();
	auto Location = Pawn->GetActorLocation();

	std::vector<std::pair<FGuid, int>> GuidAndCountsToRemove;

	auto PickaxeInstance = WorldInventory->GetPickaxeInstance();

	for (int i = 0; i < ItemInstances.Num(); ++i)
	{
		auto ItemInstance = ItemInstances.at(i);

		if (!ItemInstance)
			continue;

		auto ItemEntry = ItemInstance->GetItemEntry();

		if (RemovePickaxe && ItemInstance == PickaxeInstance)
		{
			GuidAndCountsToRemove.push_back({ ItemEntry->GetItemGuid(), ItemEntry->GetCount() });
			continue;
		}

		auto WorldItemDefinition = Cast<UFortWorldItemDefinition>(ItemEntry->GetItemDefinition());

		if (!WorldItemDefinition || std::find(IgnoreItemDefs.begin(), IgnoreItemDefs.end(), WorldItemDefinition) != IgnoreItemDefs.end())
			continue;

		if (bIgnoreSecondaryQuickbar && !IsPrimaryQuickbar(WorldItemDefinition))
			continue;

		if (!bRemoveIfNotDroppable && !WorldItemDefinition->CanBeDropped())
			continue;

		GuidAndCountsToRemove.push_back({ ItemEntry->GetItemGuid(), ItemEntry->GetCount() });

		if (bRemoveIfNotDroppable && !WorldItemDefinition->CanBeDropped())
			continue;
	
		PickupCreateData CreateData;
		CreateData.ItemEntry = ItemEntry;
		CreateData.SpawnLocation = Location;
		CreateData.SourceType = EFortPickupSourceTypeFlag::GetPlayerValue();

		AFortPickup::SpawnPickup(CreateData);
	}

	for (auto& Pair : GuidAndCountsToRemove)
	{
		WorldInventory->RemoveItem(Pair.first, nullptr, Pair.second, true);
	}

	WorldInventory->Update();
}

void AFortPlayerController::ApplyCosmeticLoadout()
{
	auto PlayerStateAsFort = Cast<AFortPlayerStateAthena>(GetPlayerState());

	if (!PlayerStateAsFort)
		return;

	auto PawnAsFort = Cast<AFortPlayerPawn>(GetMyFortPawn());

	if (!PawnAsFort)
		return;

	static auto UpdatePlayerCustomCharacterPartsVisualizationFn = FindObject<UFunction>(L"/Script/FortniteGame.FortKismetLibrary.UpdatePlayerCustomCharacterPartsVisualization");

	if (!UpdatePlayerCustomCharacterPartsVisualizationFn)
	{
		if (Addresses::ApplyCharacterCustomization)
		{
			static void* (*ApplyCharacterCustomizationOriginal)(AFortPlayerState* a1, AFortPawn* a3) = decltype(ApplyCharacterCustomizationOriginal)(Addresses::ApplyCharacterCustomization);
			ApplyCharacterCustomizationOriginal(PlayerStateAsFort, PawnAsFort);

			PlayerStateAsFort->ForceNetUpdate();
			PawnAsFort->ForceNetUpdate();
			this->ForceNetUpdate();

			return;
		}

		auto CosmeticLoadout = GetCosmeticLoadoutOffset() != -1 ? this->GetCosmeticLoadout() : nullptr;

		if (CosmeticLoadout)
		{
			/* static auto Pawn_CosmeticLoadoutOffset = PawnAsFort->GetOffset("CosmeticLoadout");

			if (Pawn_CosmeticLoadoutOffset != -1)
			{
				CopyStruct(PawnAsFort->GetPtr<__int64>(Pawn_CosmeticLoadoutOffset), CosmeticLoadout, FFortAthenaLoadout::GetStructSize());
			} */

			auto Character = CosmeticLoadout->GetCharacter();

			// LOG_INFO(LogDev, "Character: {}", __int64(Character));
			// LOG_INFO(LogDev, "Character Name: {}", Character ? Character->GetFullName() : "InvalidObject");

			if (PawnAsFort)
			{
				ApplyCID(PawnAsFort, Character, false);

				auto Backpack = CosmeticLoadout->GetBackpack();

				if (Backpack)
				{
					static auto CharacterPartsOffset = Backpack->GetOffset("CharacterParts");

					if (CharacterPartsOffset != -1)
					{
						auto& BackpackCharacterParts = Backpack->Get<TArray<UObject*>>(CharacterPartsOffset);

						for (int i = 0; i < BackpackCharacterParts.Num(); ++i)
						{
							auto BackpackCharacterPart = BackpackCharacterParts.at(i);

							if (!BackpackCharacterPart)
								continue;

							PawnAsFort->ServerChoosePart(EFortCustomPartType::Backpack, BackpackCharacterPart);
						}

						// UFortKismetLibrary::ApplyCharacterCosmetics(GetWorld(), BackpackCharacterParts, PlayerStateAsFort, &aa);
					}
				}
			}
		}
		else
		{
			static auto HeroTypeOffset = PlayerStateAsFort->GetOffset("HeroType");
			ApplyHID(PawnAsFort, PlayerStateAsFort->Get(HeroTypeOffset));
		}

		PlayerStateAsFort->ForceNetUpdate();
		PawnAsFort->ForceNetUpdate();
		this->ForceNetUpdate();

		return;
	}

	UFortKismetLibrary::StaticClass()->ProcessEvent(UpdatePlayerCustomCharacterPartsVisualizationFn, &PlayerStateAsFort);

	PlayerStateAsFort->ForceNetUpdate();
	PawnAsFort->ForceNetUpdate();
	this->ForceNetUpdate();
}

void AFortPlayerController::ServerLoadingScreenDroppedHook(UObject* Context, FFrame* Stack, void* Ret)
{
	LOG_INFO(LogDev, "ServerLoadingScreenDroppedHook!");

	auto PlayerController = (AFortPlayerController*)Context;

	PlayerController->ApplyCosmeticLoadout();

	// Entering the map is the reliable second chance: the pawn exists, the
	// client owns it, and the profile has already been fetched.
	AFortPlayerControllerAthena::ApplyProfileCosmetics(PlayerController, Cast<AFortPlayerPawn>(PlayerController->GetMyFortPawn()));

	return ServerLoadingScreenDroppedOriginal(Context, Stack, Ret);
}

void AFortPlayerController::ServerRepairBuildingActorHook(AFortPlayerController* PlayerController, ABuildingSMActor* BuildingActorToRepair)
{
	if (!BuildingActorToRepair 
		// || !BuildingActorToRepair->GetWorld()
		)
		return;

	if (BuildingActorToRepair->GetEditingPlayer())
	{
		// ClientSendMessage
		return;
	}

	float BuildingHealthPercent = BuildingActorToRepair->GetHealthPercent();

	// todo not hardcode these

	float BuildingCost = 10;
	float RepairCostMultiplier = 0.75;

	float BuildingHealthPercentLost = 1.0 - BuildingHealthPercent;
	float RepairCostUnrounded = (BuildingCost * BuildingHealthPercentLost) * RepairCostMultiplier;
	float RepairCost = std::floor(RepairCostUnrounded > 0 ? RepairCostUnrounded < 1 ? 1 : RepairCostUnrounded : 0);

	if (RepairCost < 0)
		return;

	auto ResourceItemDefinition = UFortKismetLibrary::K2_GetResourceItemDefinition(BuildingActorToRepair->GetResourceType());

	if (!ResourceItemDefinition)
		return;

	auto WorldInventory = PlayerController->GetWorldInventory();

	if (!WorldInventory)
		return;

	if (!PlayerController->DoesBuildFree())
	{
		auto ResourceInstance = WorldInventory->FindItemInstance(ResourceItemDefinition);

		if (!ResourceInstance)
			return;

		bool bShouldUpdate = false;

		if (!WorldInventory->RemoveItem(ResourceInstance->GetItemEntry()->GetItemGuid(), &bShouldUpdate, RepairCost))
			return;

		if (bShouldUpdate)
			WorldInventory->Update();
	}

	struct { AFortPlayerController* RepairingController; int ResourcesSpent; } ABuildingSMActor_RepairBuilding_Params{ PlayerController, RepairCost };

	static auto RepairBuildingFn = FindObject<UFunction>(L"/Script/FortniteGame.BuildingSMActor.RepairBuilding");
	BuildingActorToRepair->ProcessEvent(RepairBuildingFn, &ABuildingSMActor_RepairBuilding_Params);
	// PlayerController->FortClientPlaySoundAtLocation(PlayerController->StartRepairSound, BuildingActorToRepair->K2_GetActorLocation(), 0, 0);
}

void AFortPlayerController::ServerExecuteInventoryItemHook(AFortPlayerController* PlayerController, FGuid ItemGuid)
{
	auto WorldInventory = PlayerController->GetWorldInventory();

	if (!WorldInventory)
		return;

	auto ItemInstance = WorldInventory->FindItemInstance(ItemGuid);
	auto Pawn = Cast<AFortPlayerPawn>(PlayerController->GetPawn());

	if (!ItemInstance || !Pawn)
		return;

	FGuid OldGuid = Pawn->GetCurrentWeapon() ? Pawn->GetCurrentWeapon()->GetItemEntryGuid() : FGuid(-1, -1, -1, -1);
	UFortItem* OldInstance = OldGuid == FGuid(-1, -1, -1, -1) ? nullptr : WorldInventory->FindItemInstance(OldGuid);
	auto ItemDefinition = ItemInstance->GetItemEntry()->GetItemDefinition();

	if (!ItemDefinition)
		return;

	// LOG_INFO(LogDev, "Equipping ItemDefinition: {}", ItemDefinition->GetFullName());

	static auto FortGadgetItemDefinitionClass = FindObject<UClass>(L"/Script/FortniteGame.FortGadgetItemDefinition");

	UFortGadgetItemDefinition* GadgetItemDefinition = Cast<UFortGadgetItemDefinition>(ItemDefinition);

	if (GadgetItemDefinition)
	{
		static auto GetWeaponItemDefinition = FindObject<UFunction>(L"/Script/FortniteGame.FortGadgetItemDefinition.GetWeaponItemDefinition");

		if (GetWeaponItemDefinition)
		{
			ItemDefinition->ProcessEvent(GetWeaponItemDefinition, &ItemDefinition);
		}
		else
		{
			static auto GetDecoItemDefinition = FindObject<UFunction>(L"/Script/FortniteGame.FortGadgetItemDefinition.GetDecoItemDefinition");
			ItemDefinition->ProcessEvent(GetDecoItemDefinition, &ItemDefinition);
		}

		// LOG_INFO(LogDev, "Equipping Gadget: {}", ItemDefinition->GetFullName());
	}

	if (auto DecoItemDefinition = Cast<UFortDecoItemDefinition>(ItemDefinition))
	{
		if (Fortnite_Version < 18) // gg
		{
			if (Pawn->PickUpActor(nullptr, DecoItemDefinition))
			{
				Pawn->GetCurrentWeapon()->GetItemEntryGuid() = ItemGuid;

				static auto FortDecoTool_ContextTrapStaticClass = FindObject<UClass>(L"/Script/FortniteGame.FortDecoTool_ContextTrap");

				if (Pawn->GetCurrentWeapon()->IsA(FortDecoTool_ContextTrapStaticClass))
				{
					static auto ContextTrapItemDefinitionOffset = Pawn->GetCurrentWeapon()->GetOffset("ContextTrapItemDefinition");
					Pawn->GetCurrentWeapon()->Get<UObject*>(ContextTrapItemDefinitionOffset) = DecoItemDefinition;
				}
			}
		}

		return;
	}

	if (!ItemDefinition)
		return;

	if (auto Weapon = Pawn->EquipWeaponDefinition((UFortWeaponItemDefinition*)ItemDefinition, ItemInstance->GetItemEntry()->GetItemGuid()))
	{
		if (Engine_Version < 420)
		{
			static auto FortWeap_BuildingToolClass = FindObject<UClass>(L"/Script/FortniteGame.FortWeap_BuildingTool");

			if (!Weapon->IsA(FortWeap_BuildingToolClass))
				return;

			auto BuildingTool = Weapon;

			using UBuildingEditModeMetadata = UObject;
			using UFortBuildingItemDefinition = UObject;

			static auto OnRep_DefaultMetadataFn = FindObject<UFunction>(L"/Script/FortniteGame.FortWeap_BuildingTool.OnRep_DefaultMetadata");
			static auto DefaultMetadataOffset = BuildingTool->GetOffset("DefaultMetadata");

			static auto RoofPiece = FindObject<UFortBuildingItemDefinition>(L"/Game/Items/Weapons/BuildingTools/BuildingItemData_RoofS.BuildingItemData_RoofS");
			static auto FloorPiece = FindObject<UFortBuildingItemDefinition>(L"/Game/Items/Weapons/BuildingTools/BuildingItemData_Floor.BuildingItemData_Floor");
			static auto WallPiece = FindObject<UFortBuildingItemDefinition>(L"/Game/Items/Weapons/BuildingTools/BuildingItemData_Wall.BuildingItemData_Wall");
			static auto StairPiece = FindObject<UFortBuildingItemDefinition>(L"/Game/Items/Weapons/BuildingTools/BuildingItemData_Stair_W.BuildingItemData_Stair_W");

			UBuildingEditModeMetadata* OldMetadata = nullptr; // Newer versions
			OldMetadata = BuildingTool->Get<UBuildingEditModeMetadata*>(DefaultMetadataOffset);

			if (ItemDefinition == RoofPiece)
			{
				static auto RoofMetadata = FindObject<UBuildingEditModeMetadata>(L"/Game/Building/EditModePatterns/Roof/EMP_Roof_RoofC.EMP_Roof_RoofC");
				BuildingTool->Get<UBuildingEditModeMetadata*>(DefaultMetadataOffset) = RoofMetadata;
			}
			else if (ItemDefinition == StairPiece)
			{
				static auto StairMetadata = FindObject<UBuildingEditModeMetadata>(L"/Game/Building/EditModePatterns/Stair/EMP_Stair_StairW.EMP_Stair_StairW");
				BuildingTool->Get<UBuildingEditModeMetadata*>(DefaultMetadataOffset) = StairMetadata;
			}
			else if (ItemDefinition == WallPiece)
			{
				static auto WallMetadata = FindObject<UBuildingEditModeMetadata>(L"/Game/Building/EditModePatterns/Wall/EMP_Wall_Solid.EMP_Wall_Solid");
				BuildingTool->Get<UBuildingEditModeMetadata*>(DefaultMetadataOffset) = WallMetadata;
			}
			else if (ItemDefinition == FloorPiece)
			{
				static auto FloorMetadata = FindObject<UBuildingEditModeMetadata>(L"/Game/Building/EditModePatterns/Floor/EMP_Floor_Floor.EMP_Floor_Floor");
				BuildingTool->Get<UBuildingEditModeMetadata*>(DefaultMetadataOffset) = FloorMetadata;
			}

			BuildingTool->ProcessEvent(OnRep_DefaultMetadataFn, &OldMetadata);
		}
	}
}

void AFortPlayerController::ServerAttemptInteractHook(UObject* Context, FFrame* Stack)
{
	// static auto LlamaClass = FindObject<UClass>(L"/Game/Athena/SupplyDrops/Llama/AthenaSupplyDrop_Llama.AthenaSupplyDrop_Llama_C");
	static auto FortAthenaSupplyDropClass = FindObject<UClass>(L"/Script/FortniteGame.FortAthenaSupplyDrop");
	static auto BuildingItemCollectorActorClass = FindObject<UClass>(L"/Script/FortniteGame.BuildingItemCollectorActor");

	LOG_INFO(LogInteraction, "ServerAttemptInteract!");

	auto Params = Stack->Locals;

	static bool bIsUsingComponent = FindObject<UClass>(L"/Script/FortniteGame.FortControllerComponent_Interaction");

	AFortPlayerControllerAthena* PlayerController = bIsUsingComponent ? Cast<AFortPlayerControllerAthena>(((UActorComponent*)Context)->GetOwner()) :
		Cast<AFortPlayerControllerAthena>(Context);

	if (!PlayerController)
		return;

	std::string StructName = bIsUsingComponent ? "/Script/FortniteGame.FortControllerComponent_Interaction.ServerAttemptInteract" : "/Script/FortniteGame.FortPlayerController.ServerAttemptInteract";

	static auto ReceivingActorOffset = FindOffsetStruct(StructName, "ReceivingActor");
	auto ReceivingActor = *(AActor**)(__int64(Params) + ReceivingActorOffset);

	// LOG_INFO(LogInteraction, "ReceivingActor: {}", __int64(ReceivingActor));

	if (!ReceivingActor)
		return;

	// LOG_INFO(LogInteraction, "ReceivingActor Name: {}", ReceivingActor->GetFullName());

	FVector LocationToSpawnLoot = ReceivingActor->GetActorLocation() + ReceivingActor->GetActorRightVector() * 70.f + FVector{ 0, 0, 50 };

	static auto FortAthenaVehicleClass = FindObject<UClass>(L"/Script/FortniteGame.FortAthenaVehicle");
	static auto SearchAnimationCountOffset = FindOffsetStruct("/Script/FortniteGame.FortSearchBounceData", "SearchAnimationCount");

	if (auto BuildingContainer = Cast<ABuildingContainer>(ReceivingActor))
	{
		static auto bAlreadySearchedOffset = BuildingContainer->GetOffset("bAlreadySearched");
		static auto SearchBounceDataOffset = BuildingContainer->GetOffset("SearchBounceData");
		static auto bAlreadySearchedFieldMask = GetFieldMask(BuildingContainer->GetProperty("bAlreadySearched"));
		
		auto SearchBounceData = BuildingContainer->GetPtr<void>(SearchBounceDataOffset);

		if (BuildingContainer->ReadBitfieldValue(bAlreadySearchedOffset, bAlreadySearchedFieldMask))
			return;

		// LOG_INFO(LogInteraction, "bAlreadySearchedFieldMask: {}", bAlreadySearchedFieldMask);

		BuildingContainer->SpawnLoot(PlayerController->GetMyFortPawn());

		BuildingContainer->SetBitfieldValue(bAlreadySearchedOffset, bAlreadySearchedFieldMask, true);
		(*(int*)(__int64(SearchBounceData) + SearchAnimationCountOffset))++;
		BuildingContainer->BounceContainer();

		BuildingContainer->ForceNetUpdate(); // ?

		static auto OnRep_bAlreadySearchedFn = FindObject<UFunction>(L"/Script/FortniteGame.BuildingContainer.OnRep_bAlreadySearched");
		// BuildingContainer->ProcessEvent(OnRep_bAlreadySearchedFn);

		// if (BuildingContainer->ShouldDestroyOnSearch())
			// BuildingContainer->K2_DestroyActor();
	}
	else if (ReceivingActor->IsA(FortAthenaVehicleClass))
	{
		auto Vehicle = (AFortAthenaVehicle*)ReceivingActor;
		ServerAttemptInteractOriginal(Context, Stack);
		
		if (!AreVehicleWeaponsEnabled())
			return;

		auto Pawn = (AFortPlayerPawn*)PlayerController->GetMyFortPawn();

		if (!Pawn)
			return;

		auto VehicleWeaponDefinition = Pawn->GetVehicleWeaponDefinition(Vehicle);

		if (!VehicleWeaponDefinition)
		{
			LOG_INFO(LogDev, "Invalid VehicleWeaponDefinition!");
			return;
		}

		LOG_INFO(LogDev, "Equipping {}", VehicleWeaponDefinition->GetFullName());

		auto WorldInventory = PlayerController->GetWorldInventory();

		if (!WorldInventory)
			return;

		auto NewAndModifiedInstances = WorldInventory->AddItem(VehicleWeaponDefinition, nullptr, 1, 9999);

		auto NewVehicleInstance = NewAndModifiedInstances.first[0];

		if (!NewVehicleInstance)
			return;

		static auto FortItemEntrySize = FFortItemEntry::GetStructSize();

		auto& ReplicatedEntries = WorldInventory->GetItemList().GetReplicatedEntries();

		for (int i = 0; i < ReplicatedEntries.Num(); i++)
		{
			auto ReplicatedEntry = ReplicatedEntries.AtPtr(i, FortItemEntrySize);

			if (ReplicatedEntry->GetItemGuid() == NewVehicleInstance->GetItemEntry()->GetItemGuid())
			{
				WorldInventory->GetItemList().MarkItemDirty(ReplicatedEntry);
				WorldInventory->GetItemList().MarkItemDirty(NewVehicleInstance->GetItemEntry());
				WorldInventory->HandleInventoryLocalUpdate();

				PlayerController->ServerExecuteInventoryItemHook(PlayerController, NewVehicleInstance->GetItemEntry()->GetItemGuid());
			}
		}

		return;
	}
	else if (ReceivingActor->IsA(BuildingItemCollectorActorClass))
	{
		if (Engine_Version >= 424 && Fortnite_Version < 15 && ReceivingActor->GetFullName().contains("Wumba"))
		{
			static auto InteractionBeingAttemptedOffset = FindOffsetStruct(StructName, "InteractionBeingAttempted");
			auto InteractionBeingAttempted = *(EInteractionBeingAttempted*)(__int64(Params) + InteractionBeingAttemptedOffset);

			bool bIsSidegrading = InteractionBeingAttempted == EInteractionBeingAttempted::SecondInteraction ? true : false;
	
			LOG_INFO(LogDev, "bIsSidegrading: {}", (bool)bIsSidegrading);
	
			struct FWeaponUpgradeItemRow
			{
				void* FTableRowBaseInheritance;
				UFortWeaponItemDefinition*		  CurrentWeaponDef;                                  // 0x8(0x8)(Edit, ZeroConstructor, DisableEditOnInstance, IsPlainOldData, NoDestructor, HasGetValueTypeHash, NativeAccessSpecifierPublic)
				UFortWeaponItemDefinition*		  UpgradedWeaponDef;                                 // 0x10(0x8)(Edit, ZeroConstructor, DisableEditOnInstance, IsPlainOldData, NoDestructor, HasGetValueTypeHash, NativeAccessSpecifierPublic)
				EFortWeaponUpgradeCosts           WoodCost;                                          // 0x18(0x1)(Edit, ZeroConstructor, DisableEditOnInstance, IsPlainOldData, NoDestructor, HasGetValueTypeHash, NativeAccessSpecifierPublic)
				EFortWeaponUpgradeCosts           MetalCost;                                         // 0x19(0x1)(Edit, ZeroConstructor, DisableEditOnInstance, IsPlainOldData, NoDestructor, HasGetValueTypeHash, NativeAccessSpecifierPublic)
				EFortWeaponUpgradeCosts           BrickCost;                                         // 0x1A(0x1)(Edit, ZeroConstructor, DisableEditOnInstance, IsPlainOldData, NoDestructor, HasGetValueTypeHash, NativeAccessSpecifierPublic)
				EFortWeaponUpgradeDirection       Direction;
			};
	
			static auto WumbaDataTable = FindObject<UDataTable>(L"/Game/Items/Datatables/AthenaWumbaData.AthenaWumbaData");
	
			auto& LootPackagesRowMap = WumbaDataTable->GetRowMap();
	
			auto Pawn = Cast<AFortPawn>(PlayerController->GetPawn());
			auto CurrentHeldWeapon = Pawn->GetCurrentWeapon();
			auto CurrentHeldWeaponDef = CurrentHeldWeapon->GetWeaponData();
	
			auto Direction = bIsSidegrading ? EFortWeaponUpgradeDirection::Horizontal : EFortWeaponUpgradeDirection::Vertical;
	
			LOG_INFO(LogDev, "Direction: {}", (int)Direction);
	
			FWeaponUpgradeItemRow* FoundRow = nullptr;
	
			for (int i = 0; i < LootPackagesRowMap.Pairs.Elements.Data.Num(); i++)
			{
				auto& Pair = LootPackagesRowMap.Pairs.Elements.Data.at(i).ElementData.Value;
				auto First = Pair.First;
				auto Row = (FWeaponUpgradeItemRow*)Pair.Second;
	
				if (Row->CurrentWeaponDef == CurrentHeldWeaponDef && Row->Direction == Direction)
				{
					FoundRow = Row;
					break;
				}
			}
	
			if (!FoundRow)
			{
				LOG_WARN(LogGame, "Failed to find row!");
				return;
			}
	
			auto NewDefinition = FoundRow->UpgradedWeaponDef;
	
			LOG_INFO(LogDev, "UpgradedWeaponDef: {}", NewDefinition->GetFullName());
	
			int WoodCost = (int)FoundRow->WoodCost * 50;
			int StoneCost = (int)FoundRow->BrickCost * 50 - 400;
			int MetalCost = (int)FoundRow->MetalCost * 50 - 200;
	
			if (bIsSidegrading)
			{
				WoodCost = 20;
				StoneCost = 20;
				MetalCost = 20;
			}
	
			static auto WoodItemData = FindObject<UFortItemDefinition>(L"/Game/Items/ResourcePickups/WoodItemData.WoodItemData");
			static auto StoneItemData = FindObject<UFortItemDefinition>(L"/Game/Items/ResourcePickups/StoneItemData.StoneItemData");
			static auto MetalItemData = FindObject<UFortItemDefinition>(L"/Game/Items/ResourcePickups/MetalItemData.MetalItemData");
	
			auto WorldInventory = PlayerController->GetWorldInventory();
	
			auto WoodInstance = WorldInventory->FindItemInstance(WoodItemData);
			auto WoodCount = WoodInstance->GetItemEntry()->GetCount();
	
			auto StoneInstance = WorldInventory->FindItemInstance(StoneItemData);
			auto StoneCount = StoneInstance->GetItemEntry()->GetCount();
	
			auto MetalInstance = WorldInventory->FindItemInstance(MetalItemData);
			auto MetalCount = MetalInstance->GetItemEntry()->GetCount();
	
			bool bShouldUpdate = false;
	
			WorldInventory->RemoveItem(WoodInstance->GetItemEntry()->GetItemGuid(), &bShouldUpdate, WoodCost);
			WorldInventory->RemoveItem(StoneInstance->GetItemEntry()->GetItemGuid(), &bShouldUpdate, StoneCost);
			WorldInventory->RemoveItem(MetalInstance->GetItemEntry()->GetItemGuid(), &bShouldUpdate, MetalCost);
	
			WorldInventory->RemoveItem(CurrentHeldWeapon->GetItemEntryGuid(), &bShouldUpdate, 1, true);
	
			WorldInventory->AddItem(NewDefinition, &bShouldUpdate);
	
			if (bShouldUpdate)
				WorldInventory->Update();
		}
		else
		{
			auto WorldInventory = PlayerController->GetWorldInventory();
	
			if (!WorldInventory)
				return ServerAttemptInteractOriginal(Context, Stack);
	
			auto ItemCollector = ReceivingActor;
			static auto ActiveInputItemOffset = ItemCollector->GetOffset("ActiveInputItem");
			auto CurrentMaterial = ItemCollector->Get<UFortWorldItemDefinition*>(ActiveInputItemOffset); // InteractType->OptionalObjectData
	
			if (!CurrentMaterial)
				return ServerAttemptInteractOriginal(Context, Stack);
	
			int Index = 0;
	
			// this is a weird way of getting the current item collection we are on.
	
			static auto StoneItemData = FindObject<UFortResourceItemDefinition>(L"/Game/Items/ResourcePickups/StoneItemData.StoneItemData");
			static auto MetalItemData = FindObject<UFortResourceItemDefinition>(L"/Game/Items/ResourcePickups/MetalItemData.MetalItemData");
	
			if (CurrentMaterial == StoneItemData)
				Index = 1;
			else if (CurrentMaterial == MetalItemData)
				Index = 2;
	
			static auto ItemCollectionsOffset = ItemCollector->GetOffset("ItemCollections");
			auto& ItemCollections = ItemCollector->Get<TArray<FCollectorUnitInfo>>(ItemCollectionsOffset);
	
			auto ItemCollection = ItemCollections.AtPtr(Index, FCollectorUnitInfo::GetPropertiesSize());
	
			if (Fortnite_Version < 8.10)
			{
				auto Cost = ItemCollection->GetInputCount()->GetValue();
	
				if (!CurrentMaterial)
					return ServerAttemptInteractOriginal(Context, Stack);
	
				auto MatInstance = WorldInventory->FindItemInstance(CurrentMaterial);
	
				if (!MatInstance)
					return ServerAttemptInteractOriginal(Context, Stack);
	
				bool bShouldUpdate = false;
	
				if (!WorldInventory->RemoveItem(MatInstance->GetItemEntry()->GetItemGuid(), &bShouldUpdate, Cost, true))
					return ServerAttemptInteractOriginal(Context, Stack);
	
				if (bShouldUpdate)
					WorldInventory->Update();
			}
	
			for (int z = 0; z < ItemCollection->GetOutputItemEntry()->Num(); z++)
			{
				auto Entry = ItemCollection->GetOutputItemEntry()->AtPtr(z, FFortItemEntry::GetStructSize());
	
				PickupCreateData CreateData;
				CreateData.ItemEntry = FFortItemEntry::MakeItemEntry(Entry->GetItemDefinition(), Entry->GetCount(), Entry->GetLoadedAmmo(), MAX_DURABILITY, Entry->GetLevel());
				CreateData.SpawnLocation = LocationToSpawnLoot;
				CreateData.PawnOwner = PlayerController->GetMyFortPawn(); // hmm
				CreateData.bShouldFreeItemEntryWhenDeconstructed = true;
	
				AFortPickup::SpawnPickup(CreateData);
			}
	
			static auto bCurrentInteractionSuccessOffset = ItemCollector->GetOffset("bCurrentInteractionSuccess", false);
	
			if (bCurrentInteractionSuccessOffset != -1)
			{
				static auto bCurrentInteractionSuccessFieldMask = GetFieldMask(ItemCollector->GetProperty("bCurrentInteractionSuccess"));
				ItemCollector->SetBitfieldValue(bCurrentInteractionSuccessOffset, bCurrentInteractionSuccessFieldMask, true); // idek if this is needed
			}
	
			static auto DoVendDeath = FindObject<UFunction>(L"/Game/Athena/Items/Gameplay/VendingMachine/B_Athena_VendingMachine.B_Athena_VendingMachine_C.DoVendDeath");
	
			if (DoVendDeath)
			{
				ItemCollector->ProcessEvent(DoVendDeath);
				ItemCollector->K2_DestroyActor();
			}
		}
	}

	return ServerAttemptInteractOriginal(Context, Stack);
}

// ---------------------------------------------------------------------------
// Project Fuse: endgame helpers
// ---------------------------------------------------------------------------

// Grant 500 wood / 500 brick / 500 metal + Pump/AR/SMG once the player drops.
// Asset paths mirror the lategame loadout in gui.h so 19.40 resolves them.
// Endgame loadout, shared by every grant path:
//   slot 1  MK-Seven Assault Rifle, legendary   (RedDotAR_SR)
//   slot 2  Striker Pump Shotgun, epic          (CoreBurst_VR)
//   slot 3  Spider-Man's Web Shooters, mythic   (WestSausage_Parallel)
//   slot 4/5 two random heals
struct FProjectFuseHeal
{
	const char* Path;
	const char* Fallback;
	int Count;
};

// One-shot dump of every cosmetic item definition with its rarity + display
// asset, so the backend can build a shop that prices by rarity and shows the
// right tile art. Written next to the exe, read by lawin.
void ProjectFuse_DumpCosmetics()
{
	wchar_t Buffer[MAX_PATH]{};
	DWORD Length = GetModuleFileNameW(nullptr, Buffer, MAX_PATH);
	std::wstring ExePath(Buffer, Length);
	auto Slash = ExePath.find_last_of(L"\\/");

	if (Slash != std::wstring::npos)
		ExePath = ExePath.substr(0, Slash);

	std::string Dir(ExePath.begin(), ExePath.end());
	std::ofstream Out(Dir + "\\Cosmetics.txt", std::ios::trunc);

	if (!Out.is_open())
	{
		LOG_ERROR(LogDev, "Project Fuse: could not open Cosmetics.txt");
		return;
	}

	auto DumpClass = [&](const wchar_t* ClassPath, const char* Type)
	{
		auto Class = FindObject<UClass>(ClassPath);

		if (!Class)
			return 0;

		auto Items = GetAllObjectsOfClass<UObject>(Class);
		int Count = 0;

		for (auto Item : Items)
		{
			if (!Item || !Item->ClassPrivate)
				continue;

			auto RarityOffset = Item->GetOffset("Rarity", false);
			int Rarity = RarityOffset != -1 ? (int)*(uint8*)(__int64(Item) + RarityOffset) : -1;

			std::string DisplayAsset;
			auto DisplayOffset = Item->GetOffset("DisplayAssetPath", false);

			if (DisplayOffset != -1)
			{
				auto SoftPath = (FSoftObjectPath*)(__int64(Item) + DisplayOffset);

				if (SoftPath->AssetPathName.ComparisonIndex.Value)
					DisplayAsset = SoftPath->AssetPathName.ToString();
			}

			Out << Type << "|" << Item->GetName() << "|" << Rarity << "|" << DisplayAsset << "\n";
			++Count;
		}

		return Count;
	};

	int Characters = DumpClass(L"/Script/FortniteGame.AthenaCharacterItemDefinition", "AthenaCharacter");
	int Pickaxes = DumpClass(L"/Script/FortniteGame.AthenaPickaxeItemDefinition", "AthenaPickaxe");
	int Gliders = DumpClass(L"/Script/FortniteGame.AthenaGliderItemDefinition", "AthenaGlider");
	int Wraps = DumpClass(L"/Script/FortniteGame.AthenaItemWrapDefinition", "AthenaItemWrap");

	Out.close();

	LOG_INFO(LogDev, "Project Fuse: cosmetics dumped ({} chars, {} pickaxes, {} gliders, {} wraps)",
		Characters, Pickaxes, Gliders, Wraps);
}

void ProjectFuse_GiveLoadout(AFortPlayerControllerAthena* PlayerController)
{
	if (!PlayerController)
		return;

	auto WorldInventory = PlayerController->GetWorldInventory();

	if (!WorldInventory)
		return;

	auto Add = [&](const char* Path, int Count, int LoadedAmmo = -1) -> bool
	{
		static std::map<std::string, UFortItemDefinition*> Cache;
		auto Cached = Cache.find(Path);

		if (Cached != Cache.end())
		{
			if (!Cached->second)
				return false;

			WorldInventory->AddItem(Cached->second, nullptr, Count, LoadedAmmo);
			return true;
		}

		auto Definition = LoadObject<UFortItemDefinition>(std::string(Path));

		if (!Definition)
			Definition = FindObject<UFortItemDefinition>(std::wstring(Path, Path + strlen(Path)).c_str());

		Cache[Path] = Definition;

		if (!Definition)
		{
			LOG_WARN(LogDev, "Project Fuse loadout: missing {}", Path);
			return false;
		}

		WorldInventory->AddItem(Definition, nullptr, Count, LoadedAmmo);
		LOG_INFO(LogDev, "loadout add {} x{}", Path, Count);
		return true;
	};

	// Mats
	Add("/Game/Items/ResourcePickups/WoodItemData.WoodItemData", 500);
	Add("/Game/Items/ResourcePickups/StoneItemData.StoneItemData", 500);
	Add("/Game/Items/ResourcePickups/MetalItemData.MetalItemData", 500);

	// Weapons
	Add("/FlipperGameplay/Items/Weapons/RedDotAR/WID_Assault_RedDotAR_Athena_SR.WID_Assault_RedDotAR_Athena_SR", 1);
	Add("/FlipperGameplay/Items/Weapons/BurstShotgun/WID_Shotgun_CoreBurst_Athena_VR.WID_Shotgun_CoreBurst_Athena_VR", 1);
	// Slot 3: three shockwave grenades. Plain consumable, stacks like a medkit.
	Add("/Game/Athena/Items/Consumables/ShockwaveGrenade/Athena_ShockGrenade.Athena_ShockGrenade", 3);

	// Ammo for the AR + pump
	Add("/Game/Athena/Items/Ammo/AthenaAmmoDataBulletsMedium.AthenaAmmoDataBulletsMedium", 300);
	Add("/Game/Athena/Items/Ammo/AthenaAmmoDataShells.AthenaAmmoDataShells", 50);

	// Slot 4 = health, slot 5 = shields. Exactly one of each, never two of the
	// same, and a fallback in case an asset is missing on this build.
	static const FProjectFuseHeal HealthHeals[] = {
		{ "/Game/Athena/Items/Consumables/Medkit/Athena_Medkit.Athena_Medkit", "/Game/Athena/Items/Consumables/Flopper/WID_Athena_Flopper.WID_Athena_Flopper", 3 },
		{ "/Game/Athena/Items/Consumables/Flopper/JellyFish/WID_Athena_Flopper_JellyFish.WID_Athena_Flopper_JellyFish", "/Game/Athena/Items/Consumables/Medkit/Athena_Medkit.Athena_Medkit", 3 },
		{ "/Game/Athena/Items/Consumables/Flopper/WID_Athena_Flopper.WID_Athena_Flopper", "/Game/Athena/Items/Consumables/Medkit/Athena_Medkit.Athena_Medkit", 4 },
		{ "/Game/Athena/Items/Consumables/MedMist/Athena_MedMist.Athena_MedMist", "/Game/Athena/Items/Consumables/Medkit/Athena_Medkit.Athena_Medkit", 1 },
	};

	static const FProjectFuseHeal ShieldHeals[] = {
		{ "/Game/Athena/Items/Consumables/ShieldSmall/Athena_ShieldSmall.Athena_ShieldSmall", nullptr, 6 },
		{ "/Game/Athena/Items/Consumables/ShieldLarge/Athena_ShieldLarge.Athena_ShieldLarge", "/Game/Athena/Items/Consumables/ShieldSmall/Athena_ShieldSmall.Athena_ShieldSmall", 3 },
	};

	auto GiveHeal = [&](const FProjectFuseHeal* Table, int TableSize)
	{
		const auto& Heal = Table[rand() % TableSize];

		if (!Add(Heal.Path, Heal.Count) && Heal.Fallback)
			Add(Heal.Fallback, Heal.Count);
	};

	GiveHeal(HealthHeals, sizeof(HealthHeals) / sizeof(HealthHeals[0]));
	GiveHeal(ShieldHeals, sizeof(ShieldHeals) / sizeof(ShieldHeals[0]));

	WorldInventory->Update();

	LOG_INFO(LogDev, "Project Fuse: MK-Seven / Striker / 3 shockwave grenades + 2 heals granted");
}

static void GrantInventoryOnTeleport(AFortPlayerControllerAthena* PlayerController)
{
	if (!PlayerController || !Globals::bGrantLoadoutOnTeleport)
		return;

	ProjectFuse_GiveLoadout(PlayerController);
}

// ---------------------------------------------------------------------------
// Project Fuse: endgame storm.
//
// Two things matter here, both confirmed against Erbium (open source 19.x+
// gameserver):
//   - the pawn carries bIsInAnyStorm / bIsInsideSafeZone bitfields. Our pawn
//     spawns on the lobby island, gets bIsInAnyStorm = true, and 19.10 never
//     clears it, so the outside-zone effect keeps ticking at 1hp/s forever.
//   - the stock lategame path only nudges SafeZonesStartTime, so the zone
//     wanders away from the drop point and the player ends up outside.
//
// So: freeze the indicator on one fixed circle around wherever the player
// lands, and keep the storm flags in sync with that circle.
// ---------------------------------------------------------------------------
// One JSON line per finished match for the launcher to pick up:
// %LOCALAPPDATA%\ProjectFuse\match_result.json
// The launcher attributes it to the signed-in Discord account, scores it and
// credits V-Bucks.
void ProjectFuse_WriteMatchResult(AFortGameStateAthena* GameState)
{
	char Buffer[MAX_PATH]{};
	DWORD Len = GetEnvironmentVariableA("LOCALAPPDATA", Buffer, MAX_PATH);

	if (Len == 0)
		return;

	std::string Dir = std::string(Buffer) + "\\ProjectFuse";
	CreateDirectoryA(Dir.c_str(), nullptr);

	auto PlayerStates = UGameplayStatics::GetAllActorsOfClass(GetWorld(), AFortPlayerStateAthena::StaticClass());

	AFortPlayerStateAthena* Mine = nullptr;

	for (int i = 0; i < PlayerStates.Num(); ++i)
	{
		auto State = (AFortPlayerStateAthena*)PlayerStates.at(i);

		if (!State || State->IsA(FindObject<UClass>(L"/Script/FortniteGame.FortPlayerStateAthena")) == false)
			continue;

		Mine = State;
		break;
	}

	if (!Mine)
		return;

	int Kills = MemberOffsets::FortPlayerStateAthena::KillScore != -1
		? Mine->Get<int>(MemberOffsets::FortPlayerStateAthena::KillScore)
		: 0;
	int Place = Mine->GetPlace();

	if (Place <= 0)
		Place = 100;

	std::string Name = Mine->GetPlayerName().ToString();

	auto Ms = std::chrono::duration_cast<std::chrono::milliseconds>(
		std::chrono::system_clock::now().time_since_epoch()).count();

	std::ofstream Out(Dir + "\\match_result.json", std::ios::trunc);

	if (!Out.is_open())
		return;

	Out << "{\n";
	Out << "  \"matchId\": " << Ms << ",\n";
	Out << "  \"name\": \"" << Name << "\",\n";
	Out << "  \"place\": " << Place << ",\n";
	Out << "  \"kills\": " << Kills << ",\n";
	Out << "  \"won\": " << (Place <= 1 ? "true" : "false") << ",\n";
	Out << "  \"killsScore\": " << Kills << ",\n";
	Out << "  \"at\": \"" << Ms << "\"\n";
	Out << "}\n";
	Out.close();

	LOG_INFO(LogDev, "Project Fuse: match result written ({} / place {} / {} kills)", Name, Place, Kills);
}

namespace ProjectFuseStorm
{
	inline FVector FinalCenter{};
	inline float FinalRadius = 6000.f;
	inline bool bFinalCircleSet = false;
	inline bool bPendingFreeze = false;

	// Scripted endgame storm. Even step = hold, odd step = shrink toward where
	// the player is standing, so the circle keeps closing on them instead of
	// drifting into the ocean. ~95s from first circle to final circle.
	// Real endgame pacing: ~30s hold, then a 20-25s shrink, four times over.
	// Fortnite's own late phases use 30-45s waits and 40-60s shrinks with radii
	// in the 5km -> 500 range, which is what this mirrors (steps alternate
	// hold / shrink, so the count must be odd).
	static constexpr int ZoneStepCount = 11;
	static const float ZoneStepSeconds[ZoneStepCount] = { 30.f, 25.f, 30.f, 20.f, 30.f, 20.f, 30.f, 20.f, 20.f, 15.f, 15.f };
	static const float ZoneStepRadius[ZoneStepCount] = { 6000.f, 3000.f, 3000.f, 1500.f, 1500.f, 700.f, 700.f, 250.f, 250.f, 0.f, 0.f };

	inline int ZoneStep = 0;
	inline float ZoneStepStart = 0.f;
	inline float ZoneRadius = 10000.f;
	inline FVector ZoneCenter{};
	inline float ZoneFromRadius = 10000.f;
	inline FVector ZoneFromCenter{};
	inline FVector ZoneToCenter{};

	// What the client draws: the current circle (Last*) and the white preview
	// of where it closes to next (Next*), plus the matching timestamps.
	inline float ZoneLastRadius = 10000.f;
	inline FVector ZoneLastCenter{};
	inline float ZoneNextRadius = 10000.f;
	inline FVector ZoneNextCenter{};
	inline float ZoneShrinkStart = 0.f;
	inline float ZoneShrinkFinish = 0.f;
	inline FVector PendingShrinkCenter{};
	inline FVector PendingDropCenter{};
	inline bool bDropCenterSet = false;
	inline bool bBusParked = false;

	static bool IsShrinkStep(int Step)
	{
		return (Step % 2) == 1;
	}

	static AFortSafeZoneIndicator* GetIndicator(AFortGameModeAthena* GameMode)
	{
		return GameMode ? GameMode->GetSafeZoneIndicator() : nullptr;
	}

	// Drop target = the late-game zone center the map picked, so the circle is
	// never sitting on top of the ocean or a random glide path.
	static FVector PickDropPoint(AFortGameModeAthena* GameMode, AFortPawn* Pawn)
	{
		// Anchor on the player: they just left the bus, so the first circle opens
		// where they are instead of wherever the map's phase list points (which
		// can be open ocean) .
		if (Pawn)
		{
			FVector Center = Pawn->GetActorLocation();
			Center.Z = 0.f;
			return Center;
		}

		// The indicator's own center is always a legal, on-land zone center.
		if (auto Indicator = GetIndicator(GameMode))
		{
			static auto LastCenterOffset = Indicator->GetOffset("LastCenter", false);

			if (LastCenterOffset != -1)
			{
				FVector Center = *(FVector*)(__int64(Indicator) + LastCenterOffset);
				Center.Z = 0.f;
				return Center;
			}
		}

		static auto SafeZoneLocationsOffset = GameMode->GetOffset("SafeZoneLocations", false);

		if (SafeZoneLocationsOffset != -1)
		{
			auto& Zones = GameMode->Get<TArray<FVector>>(SafeZoneLocationsOffset);

			if (Zones.Num() >= 4)
			{
				FVector Center = Zones.at(3);
				Center.Z = 0.f;
				return Center;
			}
		}

		FVector Center = Pawn ? Pawn->GetActorLocation() : FVector{};
		Center.Z = 0.f;
		return Center;
	}

	// Boolean properties on these classes are bitfields, so they need the mask
	// instead of a plain byte write.
	static void SetBit(UObject* Object, const char* Name, bool Value)
	{
		auto Property = Object->GetProperty(Name, false);

		if (!Property)
			return;

		int Offset = *(int*)(__int64(Property) + Offsets::Offset_Internal);
		Object->SetBitfieldValue(Offset, GetFieldMask(Property), Value);
	}

	static void MarkInsideStorm(UObject* Pawn)
	{
		SetBit(Pawn, "bIsInAnyStorm", false);
		SetBit(Pawn, "bIsInsideSafeZone", true);
	}

	static void MarkOutsideStorm(UObject* Pawn)
	{
		SetBit(Pawn, "bIsInAnyStorm", true);
		SetBit(Pawn, "bIsInsideSafeZone", false);
	}

	// Keeps the shrink timeline going. Radius/center are written straight into
	// the indicator every tick, so the engine's own phase machine is irrelevant.
	// Real Battle Royale picks the next circle at random, fully inside the
	// current one. Same here: a random bearing and distance that still leaves
	// room for the smaller circle, so the zone walks away from the player and
	// they have to rotate into it.
	static FVector PickNextCenter(const FVector& CurrentCenter, float CurrentRadius, float NextRadius)
	{
		// Deliberately more aggressive than retail: the next center is placed a
		// full current-radius away, so the safe zone travels through the storm
		// and camping one spot stops working.
		float MaxOffset = CurrentRadius * 0.9f;

		if (NextRadius > CurrentRadius)
			MaxOffset = 0.f;

		// Always the furthest legal offset in a random direction: the next circle
		// ends up tangent to the current one, so the safe zone sweeps across the
		// map every phase instead of parking in the middle.
		float Angle = (float)(rand() % 3600) / 3600.f * 6.2831853f;
		float Distance = MaxOffset;

		FVector Center = CurrentCenter;
		Center.X += cosf(Angle) * Distance;
		Center.Y += sinf(Angle) * Distance;
		Center.Z = 0.f;
		return Center;
	}

	static void EnterStep(int Step, float Now, const FVector& PlayerPosition, float CurrentRadius, const FVector& CurrentCenter)
	{
		ZoneStep = Step;
		ZoneStepStart = Now;
		ZoneFromRadius = CurrentRadius;
		ZoneFromCenter = CurrentCenter;
		ZoneRadius = CurrentRadius;
		ZoneCenter = CurrentCenter;
		ZoneLastRadius = CurrentRadius;
		ZoneLastCenter = CurrentCenter;

		int NextStep = (Step + 1 < ZoneStepCount) ? Step + 1 : Step;

		if (IsShrinkStep(Step))
		{
			// Use the target picked while we were holding.
			ZoneToCenter = PendingShrinkCenter;
			ZoneNextRadius = ZoneStepRadius[Step];
			ZoneNextCenter = ZoneToCenter;
			ZoneShrinkStart = Now;
			ZoneShrinkFinish = Now + ZoneStepSeconds[Step];
		}
		else
		{
			// Pick (and show) where this hold closes into.
			PendingShrinkCenter = PickNextCenter(CurrentCenter, CurrentRadius, ZoneStepRadius[NextStep]);

			ZoneToCenter = CurrentCenter;
			ZoneNextRadius = ZoneStepRadius[NextStep];
			ZoneNextCenter = PendingShrinkCenter;
			ZoneShrinkStart = Now + ZoneStepSeconds[Step];
			ZoneShrinkFinish = ZoneShrinkStart + ZoneStepSeconds[NextStep];
		}
	}

	static void AdvanceZone(AFortGameStateAthena* GameState, const FVector& PlayerPosition)
	{
		float Now = GameState->GetServerWorldTimeSeconds();

		if (ZoneStepStart == 0.f)
		{
			EnterStep(0, Now, PlayerPosition, FinalRadius, FinalCenter);
			return;
		}

		float Duration = ZoneStepSeconds[ZoneStep];
		float Elapsed = Now - ZoneStepStart;

		if (Elapsed >= Duration && ZoneStep < ZoneStepCount - 1)
		{
			EnterStep(ZoneStep + 1, Now, PlayerPosition, ZoneRadius, ZoneCenter);
			Elapsed = 0.f;
			Duration = ZoneStepSeconds[ZoneStep];
		}

		if (IsShrinkStep(ZoneStep))
		{
			float Alpha = Duration > 0.f ? Elapsed / Duration : 1.f;

			if (Alpha < 0.f) Alpha = 0.f;
			if (Alpha > 1.f) Alpha = 1.f;

			float TargetRadius = ZoneStepRadius[ZoneStep];

			ZoneRadius = ZoneFromRadius + (TargetRadius - ZoneFromRadius) * Alpha;
			ZoneCenter.X = ZoneFromCenter.X + (ZoneToCenter.X - ZoneFromCenter.X) * Alpha;
			ZoneCenter.Y = ZoneFromCenter.Y + (ZoneToCenter.Y - ZoneFromCenter.Y) * Alpha;

			// Live shrink: current circle animates from where we were to the target.
			ZoneLastRadius = ZoneFromRadius;
			ZoneLastCenter = ZoneFromCenter;
			ZoneNextRadius = TargetRadius;
			ZoneNextCenter = ZoneToCenter;
			ZoneShrinkStart = ZoneStepStart;
			ZoneShrinkFinish = ZoneStepStart + Duration;
		}
		else
		{
			ZoneRadius = ZoneFromRadius;
		}
	}

	static bool WriteCircle(AFortGameModeAthena* GameMode, AFortGameStateAthena* GameState)
	{
		auto Indicator = GetIndicator(GameMode);

		if (!Indicator || !GameState)
			return false;

		float Now = GameState->GetServerWorldTimeSeconds();

		static auto RadiusOffset = Indicator->GetOffset("Radius", false);
		static auto LastRadiusOffset = Indicator->GetOffset("LastRadius", false);
		static auto NextRadiusOffset = Indicator->GetOffset("NextRadius", false);
		static auto NextNextRadiusOffset = Indicator->GetOffset("NextNextRadius", false);
		static auto LastCenterOffset = Indicator->GetOffset("LastCenter", false);
		static auto NextCenterOffset = Indicator->GetOffset("NextCenter", false);
		static auto NextNextCenterOffset = Indicator->GetOffset("NextNextCenter", false);
		static auto StartOffset = Indicator->GetOffset("SafeZoneStartShrinkTime", false);
		static auto FinishOffset = Indicator->GetOffset("SafeZoneFinishShrinkTime", false);

		if (RadiusOffset == -1 || LastCenterOffset == -1 || NextCenterOffset == -1)
			return false;

		// Every slot gets the same value, so whatever the game interpolates or
		// replicates ends up on our number.
		*(float*)(__int64(Indicator) + RadiusOffset) = ZoneRadius;

		if (NextNextRadiusOffset != -1) *(float*)(__int64(Indicator) + NextNextRadiusOffset) = ZoneNextRadius;

		if (LastRadiusOffset != -1) *(float*)(__int64(Indicator) + LastRadiusOffset) = ZoneLastRadius;
		if (NextRadiusOffset != -1) *(float*)(__int64(Indicator) + NextRadiusOffset) = ZoneNextRadius;

		*(FVector*)(__int64(Indicator) + LastCenterOffset) = ZoneLastCenter;
		*(FVector*)(__int64(Indicator) + NextCenterOffset) = ZoneNextCenter;
		if (NextNextCenterOffset != -1) *(FVector*)(__int64(Indicator) + NextNextCenterOffset) = ZoneNextCenter;

		// Real timestamps: the HUD under the minimap counts down from these, so
		// they track the scripted steps instead of showing a 277h placeholder.
		if (StartOffset != -1) *(float*)(__int64(Indicator) + StartOffset) = ZoneShrinkStart;
		if (FinishOffset != -1) *(float*)(__int64(Indicator) + FinishOffset) = ZoneShrinkFinish;

		return true;
	}

	// 19.10 waits ~60s after entering SafeZones before it even spawns the
	// indicator. Push SafeZonesStartTime into the past and ask the game mode to
	// jump straight into a phase, so the circle exists when we land.
	static void ForceStormStart(AFortGameModeAthena* GameMode, AFortGameStateAthena* GameState)
	{
		float Now = GameState->GetServerWorldTimeSeconds();

		static auto StartTimeOffset = GameState->GetOffset("SafeZonesStartTime", false);

		if (StartTimeOffset != -1)
			*(float*)(__int64(GameState) + StartTimeOffset) = Now - 120.f;

		static auto JumpFn = FindObject<UFunction>(L"/Script/FortniteGame.FortGameModeAthena.JumpToSafeZonePhase");

		// Only dispatch when the function truly takes no parameters, otherwise
		// ProcessEvent would read a params block we do not have.
		if (JumpFn && JumpFn->GetPropertiesSize() == 0)
			GameMode->ProcessEvent(JumpFn, nullptr);
	}

	static void SetState(AFortSafeZoneIndicator* Indicator, EFortSafeZoneState State)
	{
		if (!Indicator)
			return;

		static auto StateOffset = Indicator->GetOffset("SafeZoneState", false);

		if (StateOffset != -1)
			*(uint8*)(__int64(Indicator) + StateOffset) = (uint8)State;

		if (AFortSafeZoneIndicator::OnSafeZoneStateChangeOriginal)
			AFortSafeZoneIndicator::OnSafeZoneStateChangeOriginal(Indicator, State, false);
	}

	// First circle: starts at 10km on the drop point and the timeline takes it
	// down from there.
	static void StartZone(AFortGameModeAthena* GameMode, AFortGameStateAthena* GameState, const FVector& Center)
	{
		FVector FlatCenter = Center;
		FlatCenter.Z = 0.f;

		FinalCenter = FlatCenter;
		FinalRadius = ZoneStepRadius[0];
		ZoneCenter = FlatCenter;
		ZoneFromCenter = FlatCenter;
		ZoneToCenter = FlatCenter;
		ZoneFromRadius = FinalRadius;
		ZoneRadius = FinalRadius;
		ZoneStep = 0;
		ZoneStepStart = GameState->GetServerWorldTimeSeconds();
		bFinalCircleSet = true;

		auto Indicator = GetIndicator(GameMode);

		if (!Indicator)
		{
			LOG_WARN(LogZone, "Project Fuse: no SafeZoneIndicator yet, will pin when it spawns");
			return;
		}

		PendingShrinkCenter = PickNextCenter(FlatCenter, FinalRadius, ZoneStepRadius[1]);
		EnterStep(0, ZoneStepStart, FlatCenter, FinalRadius, FlatCenter);

		// Stop the engine's own phase machine from resolving the phases we are
		// driving. Without this it fires StartNewSafeZonePhase at every one of
		// our shrink ends and walks the phase counter toward EndGame.
		SetBit(GameState, "bPlaylistStoppedSafeZonePhases", true);

		SetState(Indicator, EFortSafeZoneState::Holding);
		WriteCircle(GameMode, GameState);

		LOG_INFO(LogZone, "Project Fuse: storm started at {} {} radius {}", FlatCenter.X, FlatCenter.Y, FinalRadius);
	}

	static void RemoveStormEffect(AFortPlayerController* PlayerController)
	{
		if (!PlayerController)
			return;

		auto ControllerAthena = Cast<AFortPlayerControllerAthena>(PlayerController);

		if (!ControllerAthena)
			return;

		auto PlayerState = ControllerAthena->GetPlayerStateAthena();

		if (!PlayerState)
			return;

		auto AbilitySystem = PlayerState->GetAbilitySystemComponent();

		if (!AbilitySystem)
			return;

		static auto StormEffectClass = FindObject<UClass>(L"/Game/Athena/SafeZone/GE_OutsideSafeZoneDamage.GE_OutsideSafeZoneDamage_C");

		if (!StormEffectClass)
			return;

		AbilitySystem->RemoveActiveGameplayEffectBySourceEffect(StormEffectClass, -1, AbilitySystem);
	}

	static void ApplyStormEffect(AFortPlayerController* PlayerController)
	{
		auto ControllerAthena = Cast<AFortPlayerControllerAthena>(PlayerController);

		if (!ControllerAthena)
			return;

		auto PlayerState = ControllerAthena->GetPlayerStateAthena();

		if (!PlayerState)
			return;

		auto AbilitySystem = PlayerState->GetAbilitySystemComponent();

		if (!AbilitySystem)
			return;

		static auto StormEffectClass = FindObject<UClass>(L"/Game/Athena/SafeZone/GE_OutsideSafeZoneDamage.GE_OutsideSafeZoneDamage_C");

		if (!StormEffectClass)
			return;

		AbilitySystem->ApplyGameplayEffectToSelf(StormEffectClass, 1.f, FGameplayEffectContextHandle());
	}

	// GE_OutsideSafeZoneDamage has no SetByCaller magnitude when we apply it
	// ourselves, so it ticks nothing. Drive the numbers directly and keep the
	// effect on the pawn purely for the HUD/vignette.
	static void TickStormDamage(AFortGameStateAthena* GameState, AFortPlayerPawn* Pawn, float Now)
	{
		static float NextTick = 0.f;

		if (Now < NextTick)
			return;

		NextTick = Now + 1.f;

		float Fraction = 0.01f;
		static auto DamageOffset = GameState->GetOffset("SafeZoneDamage", false);

		if (DamageOffset != -1)
		{
			float Value = *(float*)(__int64(GameState) + DamageOffset);

			if (Value > 0.0001f)
				Fraction = Value;
		}

		// Real storm damage ramps with the phase; because the engine's phase
		// counter is frozen here, scale it with our own step instead (2..10hp/s).
		float StepFraction = 0.02f + 0.01f * (float)ZoneStep;

		if (StepFraction > Fraction)
			Fraction = StepFraction;

		float Damage = 100.f * Fraction; // SafeZoneDamage is a fraction of max HP

		// Storm damage goes straight to health in Fortnite; shields do not help.
		{
			float Health = Pawn->GetHealth();
			float NewHealth = Health - Damage;

			if (NewHealth > 0.f)
			{
				Pawn->SetHealth(NewHealth);
			}
			else
			{
				// SetHealth(0) does not run the death pipeline, so force it.
				Pawn->SetHealth(0.f);

				static auto ForceKillFn = FindObject<UFunction>(L"/Script/FortniteGame.FortPawn.ForceKill");

				if (ForceKillFn)
				{
					FGameplayTag DeathReason;
					AController* KillerController = nullptr;
					AActor* KillerActor = nullptr;
					struct { FGameplayTag DeathReason; AController* KillerController; AActor* KillerActor; } Params{ DeathReason, KillerController, KillerActor };

					Pawn->ProcessEvent(ForceKillFn, &Params);
				}
			}
		}
	}

	// Retail never re-applies the loadout when the match pawn replaces the lobby
	// pawn, so the match pawn comes up with the default body. Watch the pawn and
	// push the profile again whenever it changes.
	static void KeepCosmetics(AFortPlayerController* PlayerController, AFortPlayerPawn* Pawn, float Now)
	{
		static UObject* LastPawn = nullptr;
		static float RetryAt = 0.f;
		static float GiveUpAt = 0.f;

		if (!PlayerController || !Pawn || !Pawn->GetPlayerState())
			return;

		if ((UObject*)Pawn != LastPawn)
		{
			LastPawn = Pawn;
			RetryAt = Now + 1.f;
			GiveUpAt = Now + 3.5f; // two retries, not fifteen
			AFortPlayerControllerAthena::ApplyProfileCosmetics(PlayerController, Pawn);
			return;
		}

		// 19.10 refuses the apply until the client has the parts preloaded, so
		// keep pushing for a few seconds instead of firing once and hoping.
		if (RetryAt > 0.f && Now >= RetryAt && Now < GiveUpAt)
		{
			RetryAt = Now + 1.f;
			AFortPlayerControllerAthena::ApplyProfileCosmetics(PlayerController, Pawn);
		}
	}

	// Park the bus above the chosen drop point: endgame drop, everyone off at the
	// same place instead of a tour of the whole map.
	static bool PositionBus(AFortGameStateAthena* GameState, const FVector& Center)
	{
		static auto AircraftsOffset = GameState->GetOffset("Aircrafts", false);

		if (AircraftsOffset == -1)
			return false;

		auto& Aircrafts = GameState->Get<TArray<AActor*>>(AircraftsOffset);
		float Now = GameState->GetServerWorldTimeSeconds();

		FVector Location = Center;
		Location.Z = 30000.f;

		for (int i = 0; i < Aircrafts.Num(); ++i)
		{
			auto Aircraft = Aircrafts.at(i);

			if (!Aircraft)
				continue;

			Aircraft->TeleportTo(Location, Aircraft->GetActorRotation());

			auto SetTime = [&](const char* Name, float Value)
			{
				int Offset = Aircraft->GetOffset(Name, false);

				if (Offset != -1)
					*(float*)(__int64(Aircraft) + Offset) = Value;
			};

			// Doors open immediately: the client's "doors will open in Ns" banner
			// never refreshes, so there is nothing to count down from.
			SetTime("FlightStartTime", Now);
			SetTime("FlightEndTime", Now + 60.f);
			SetTime("DropStartTime", Now);
			SetTime("DropEndTime", Now + 40.f);
			SetTime("FlightElapsedTime", 0.f);
			SetTime("ReplicatedFlightTimestamp", Now);

			static auto FlightInfoOffset = Aircraft->GetOffset("FlightInfo", false);

			if (FlightInfoOffset != -1)
			{
				auto Info = Aircraft->GetPtr<FAircraftFlightInfo>(FlightInfoOffset);

				Info->GetFlightSpeed() = 0.f;
				Info->GetFlightStartLocation() = Location;
				Info->GetTimeTillDropStart() = 0.f;
				Info->GetTimeTillDropEnd() = 40.f;
				Info->GetTimeTillFlightEnd() = 60.f;
			}
		}

		LOG_INFO(LogZone, "Project Fuse: bus parked over {} {}", Location.X, Location.Y);
		return Aircrafts.Num() > 0;
	}

	// Called from the net driver tick (game thread).
	void Tick()
	{
		auto World = GetWorld();

		if (!World)
			return;

		auto GameMode = (AFortGameModeAthena*)World->GetGameMode();

		if (!GameMode)
			return;

		auto GameState = GameMode->GetGameStateAthena();

		if (!GameState)
			return;

		float Now = GameState->GetServerWorldTimeSeconds();

		static float NextCheck = 0.f;

		if (Now < NextCheck)
			return;

		NextCheck = Now + 0.4f;

		static bool bCosmeticsDumped = false;
		static float CosmeticsDumpAt = 0.f;

		// Give the object registry a few seconds to stream the item definitions
		// in, then dump once (both host and client do it; last write wins).
		if (!bCosmeticsDumped)
		{
			if (CosmeticsDumpAt == 0.f)
				CosmeticsDumpAt = Now + 20.f;
			else if (Now >= CosmeticsDumpAt)
			{
				bCosmeticsDumped = true;
				ProjectFuse_DumpCosmetics();
			}
		}

		// Warmup: keep the 60s lobby wait, but push the phase change explicitly
		// when it ends so the client's banner actually hides.
		{
			static float WarmupEnteredAt = 0.f;

			if (GameState->GetGamePhase() == EAthenaGamePhase::Warmup)
			{
				static auto WarmupEndOffset = GameState->GetOffset("WarmupCountdownEndTime", false);
				static auto WarmupStartOffset = GameState->GetOffset("WarmupCountdownStartTime", false);

				if (WarmupEnteredAt == 0.f)
				{
					WarmupEnteredAt = Now;

					if (WarmupStartOffset != -1) *(float*)(__int64(GameState) + WarmupStartOffset) = Now;
					if (WarmupEndOffset != -1) *(float*)(__int64(GameState) + WarmupEndOffset) = Now + 60.f;

					LOG_INFO(LogDev, "Project Fuse: warmup started (60s)");
				}
				else if (Now - WarmupEnteredAt > 60.f)
				{
					WarmupEnteredAt = 0.f;
					LOG_INFO(LogDev, "Project Fuse: warmup over, starting aircraft");

					GameMode->StartAircraftPhase();

					// force the client to re-read the phase and hide its banner
					if (auto OnRepGamePhase = FindObject<UFunction>("/Script/FortniteGame.FortGameStateAthena.OnRep_GamePhase"))
						GameState->ProcessEvent(OnRepGamePhase, nullptr);
				}
			}
			else
			{
				WarmupEnteredAt = 0.f;
			}
		}

		// Match over -> hand the process back so the launcher supervisor brings the
		// server up again for the next game. RestartGame() is unreliable on 19.10
		// (Reboot has it disabled for this reason), so exiting is the dependable
		// loop: injector sees the host go down, relaunches the chain.
		{
			static constexpr float RestartDelay = 20.f;   // let the result screen show
			static constexpr float MatchTimeLimit = 480.f; // hard ceiling from SafeZones

			static float MatchEndedAt = 0.f;
			static float SafeZonesEnteredAt = 0.f;
			static bool bRestartIssued = false;

			if (GameState->GetGamePhase() >= EAthenaGamePhase::SafeZones && SafeZonesEnteredAt == 0.f)
				SafeZonesEnteredAt = Now;

			if (GameState->GetGamePhase() < EAthenaGamePhase::SafeZones)
				SafeZonesEnteredAt = 0.f;

			if (GameState->GetGamePhase() == EAthenaGamePhase::EndGame)
			{
				if (MatchEndedAt == 0.f)
				{
					MatchEndedAt = Now;
					LOG_INFO(LogDev, "Project Fuse: match ended, restarting the server in {}s", (int)RestartDelay);
				}
			}

			bool bTimeLimitHit = SafeZonesEnteredAt != 0.f && !bRestartIssued &&
				(Now - SafeZonesEnteredAt) >= MatchTimeLimit;

			if (bTimeLimitHit && MatchEndedAt == 0.f)
			{
				MatchEndedAt = Now;
				LOG_WARN(LogDev, "Project Fuse: match time limit hit after {}s", (int)(Now - SafeZonesEnteredAt));
			}

			if (MatchEndedAt != 0.f && !bRestartIssued && Now - MatchEndedAt >= RestartDelay)
			{
				bRestartIssued = true;

				LOG_INFO(LogDev, "Project Fuse: restarting the server for the next match");

				ProjectFuse_WriteMatchResult(GameState);

				// Host only - the visual client never loads this dll.
				TerminateProcess(GetCurrentProcess(), 0);
			}

			if (GameState->GetGamePhase() == EAthenaGamePhase::Warmup)
			{
				MatchEndedAt = 0.f;
				bRestartIssued = false;
			}
		}

		bool bLategame = Globals::bLateGame.load();

		if (bLategame && GameState->GetGamePhase() == EAthenaGamePhase::Aircraft && !bDropCenterSet)
		{
			bDropCenterSet = true;

			// Artemis_Terrain: the map UI frame is 299,926cm wide and centred on
			// world X 8,500 / Y 508 (from the game's own map capture frame). That
			// is the island centre - averaging the zone list pointed ~40km south
			// of it, which is why drops kept landing near the south edge.
			const FVector MapCenter{ 8500.f, 508.f, 0.f };

			// middle / right / left / up / down
			static const FVector Offsets[] = {
				{ 0.f, 0.f, 0.f },
				{ 30000.f, 0.f, 0.f },
				{ -30000.f, 0.f, 0.f },
				{ 0.f, 30000.f, 0.f },
				{ 0.f, -30000.f, 0.f },
			};

			const FVector& Offset = Offsets[rand() % 5];

			PendingDropCenter.X = MapCenter.X + Offset.X;
			PendingDropCenter.Y = MapCenter.Y + Offset.Y;
			PendingDropCenter.Z = 0.f;

			LOG_INFO(LogZone, "Project Fuse: drop point {} {} (island centre {} {})",
				PendingDropCenter.X, PendingDropCenter.Y, MapCenter.X, MapCenter.Y);
		}

		// Park once. Re-running this every tick kept pushing DropStartTime ahead
		// by 3s, which is why the doors sat on "OPEN IN 3s" forever.
		if (bLategame && bDropCenterSet && !bBusParked && GameState->GetGamePhase() == EAthenaGamePhase::Aircraft)
		{
			if (PositionBus(GameState, PendingDropCenter))
				bBusParked = true;
		}

		if (bLategame && bFinalCircleSet)
			WriteCircle(GameMode, GameState);

		auto NetDriver = World->GetNetDriver();

		if (!NetDriver)
			return;

		auto& ClientConnections = NetDriver->GetClientConnections();

		for (int i = 0; i < ClientConnections.Num(); ++i)
		{
			auto PlayerController = Cast<AFortPlayerController>(ClientConnections.at(i)->GetPlayerController());

			if (!PlayerController)
				continue;

			auto Pawn = Cast<AFortPlayerPawn>(PlayerController->GetPawn());

			if (!Pawn)
				continue;

			KeepCosmetics(PlayerController, Pawn, Now);

			// Grant the loadout on the game thread once the match is running;
			// the old worker thread touched the inventory off-thread.
			{
				static UObject* LastLoadoutPawn = nullptr;

				if (GameState->GetGamePhase() >= EAthenaGamePhase::SafeZones && (UObject*)Pawn != LastLoadoutPawn)
				{
					LastLoadoutPawn = Pawn;

					if (auto ControllerAthena = Cast<AFortPlayerControllerAthena>(PlayerController))
						ProjectFuse_GiveLoadout(ControllerAthena);
				}
			}

			if (!bLategame)
				continue;

			EAthenaGamePhase Phase = GameState->GetGamePhase();

			// Never touch the storm before the match has actually left warmup.
			// JumpToSafeZonePhase during warmup destroys the pawn.
			if (Phase <= EAthenaGamePhase::Warmup)
			{
				bFinalCircleSet = false;
				bPendingFreeze = false;
				bDropCenterSet = false;
				bBusParked = false;
				continue;
			}

			if (Phase == EAthenaGamePhase::SafeZones)
			{
				static float ArmedAt = 0.f;

				if (!bFinalCircleSet)
				{
					if (ArmedAt == 0.f)
					{
						ArmedAt = Now;
						LOG_INFO(LogZone, "Project Fuse: storm freeze armed");
					}

					if (!GetIndicator(GameMode) && Now >= ArmedAt + 2.f)
					{
						static float NextKick = 0.f;

						if (Now >= NextKick)
						{
							NextKick = Now + 1.f;
							ForceStormStart(GameMode, GameState);
							LOG_INFO(LogZone, "Project Fuse: kicked storm start");
						}
					}

					// Open the circle on the shared drop point so everyone who
					// jumped from the parked bus is inside it.
					if (GetIndicator(GameMode))
					{
						FVector Center = PendingDropCenter;

						if (Center.X == 0.f && Center.Y == 0.f)
						{
							Center = Pawn->GetActorLocation();
							Center.Z = 0.f;
						}

						StartZone(GameMode, GameState, Center);
					}
				}
			}

			if (!bFinalCircleSet)
			{
				MarkInsideStorm(Pawn);
				RemoveStormEffect(PlayerController);
				continue;
			}

			// One player, so the circle closes toward the first connected pawn.
			if (i == 0)
			{
				AdvanceZone(GameState, Pawn->GetActorLocation());
				WriteCircle(GameMode, GameState);
			}

			FVector Location = Pawn->GetActorLocation();
			float DeltaX = Location.X - ZoneCenter.X;
			float DeltaY = Location.Y - ZoneCenter.Y;
			bool bInside = DeltaX * DeltaX + DeltaY * DeltaY <= ZoneRadius * ZoneRadius;

			static UObject* LastOutsidePawn = nullptr;

			if (bInside)
			{
				MarkInsideStorm(Pawn);
				RemoveStormEffect(PlayerController);
				LastOutsidePawn = nullptr;
			}
			else
			{
				MarkOutsideStorm(Pawn);

				// The engine will not apply the effect on its own build when we
				// own the circle, so hand it over once per entry.
				if ((UObject*)Pawn != LastOutsidePawn)
				{
					LastOutsidePawn = Pawn;
					ApplyStormEffect(PlayerController);
				}

				TickStormDamage(GameState, Pawn, Now);
			}
		}
	}
}

void ProjectFuse_TickFlush()
{
	ProjectFuseStorm::Tick();
}

// Drop the pawn into the final circle, start the storm, and publish the zone
// center to %LOCALAPPDATA%\ProjectFuse\zone.txt for the UI DLL.
// Note: this SDK doesn't model line traces, so we let normal gravity settle the pawn.
static void ProjectFuse_ApplySmallZone(AFortGameModeAthena* GameMode, AFortGameStateAthena* GameState, AFortPawn* Pawn)
{
	if (!Globals::bSmallZoneOnDrop || !GameMode || !GameState || !Pawn)
		return;

	static auto SafeZoneLocationsOffset = GameMode->GetOffset("SafeZoneLocations");
	if (SafeZoneLocationsOffset == -1)
		return;

	auto& Zones = GameMode->Get<TArray<FVector>>(SafeZoneLocationsOffset);
	if (Zones.Num() < 4)
		return;

	FVector Center = Zones.at(3);
	Center.Z += 5000.f; // above every hill on Artemis, gravity settles the pawn
	Pawn->TeleportTo(Center, FRotator());
	LOG_INFO(LogDev, "Project Fuse: dropped at zone center {} {} {}", Center.X, Center.Y, Center.Z);

	char buf[MAX_PATH];
	DWORD n = GetEnvironmentVariableA("LOCALAPPDATA", buf, MAX_PATH);
	if (n > 0 && n < MAX_PATH)
	{
		std::string dir = std::string(buf) + "\\ProjectFuse";
		CreateDirectoryA(dir.c_str(), nullptr);
		std::ofstream f(dir + "\\zone.txt");
		if (f) f << Center.X << " " << Center.Y << " " << Center.Z;
	}

	// The client owns its position while skydiving, so the server teleport is
	// only a hint. Arm the freeze and center the circle where the pawn actually
	// touches down (handled in ProjectFuseStorm::Tick).
	ProjectFuseStorm::bPendingFreeze = true;
}

void AFortPlayerController::ServerAttemptAircraftJumpHook(AFortPlayerController* PC, FRotator ClientRotation)
{
	auto PlayerController = Cast<AFortPlayerControllerAthena>(Engine_Version < 424 ? PC : ((UActorComponent*)PC)->GetOwner());

	if (Engine_Version < 424 && !Globals::bLateGame.load())
		return ServerAttemptAircraftJumpOriginal(PC, ClientRotation);

	if (!PlayerController)
		return ServerAttemptAircraftJumpOriginal(PC, ClientRotation);

	// if (!PlayerController->bInAircraft) 
		// return;

	LOG_INFO(LogDev, "ServerAttemptAircraftJumpHook!");

	auto GameMode = (AFortGameModeAthena*)GetWorld()->GetGameMode();
	auto GameState = GameMode->GetGameStateAthena();

	AActor* AircraftToJumpFrom = nullptr;

	static auto AircraftsOffset = GameState->GetOffset("Aircrafts", false);

	if (AircraftsOffset == -1)
	{
		static auto AircraftOffset = GameState->GetOffset("Aircraft");
		AircraftToJumpFrom = GameState->Get<AActor*>(AircraftOffset);
	}
	else
	{
		auto Aircrafts = GameState->GetPtr<TArray<AActor*>>(AircraftsOffset);
		AircraftToJumpFrom = Aircrafts->Num() > 0 ? Aircrafts->at(0) : nullptr; // skunky
	}

	if (!AircraftToJumpFrom)
		return ServerAttemptAircraftJumpOriginal(PC, ClientRotation);

	if (false)
	{
		auto NewPawn = GameMode->SpawnDefaultPawnForHook(GameMode, (AController*)PlayerController, AircraftToJumpFrom);
		PlayerController->Possess(NewPawn);
	}
	else
	{
		if (false)
		{
			// honestly idk why this doesnt work ( ithink its suppsoed to be spectator)

			auto NAME_Inactive = UKismetStringLibrary::Conv_StringToName(L"NAME_Inactive");

			LOG_INFO(LogDev, "name Comp: {}", NAME_Inactive.ComparisonIndex.Value);

			PlayerController->GetStateName() = NAME_Inactive;
			PlayerController->SetPlayerIsWaiting(true);
			PlayerController->ServerRestartPlayer();
		}
		else
		{
			GameMode->RestartPlayer(PlayerController);
		}

		// we are supposed to do some skydivign stuff here but whatever
	}

	auto NewPawnAsFort = PlayerController->GetMyFortPawn();

	if (Fortnite_Version >= 18) // TODO (Milxnor) Find a better fix and move this
	{
		static auto StormEffectClass = FindObject<UClass>(L"/Game/Athena/SafeZone/GE_OutsideSafeZoneDamage.GE_OutsideSafeZoneDamage_C");
		auto PlayerState = PlayerController->GetPlayerStateAthena();

		PlayerState->GetAbilitySystemComponent()->RemoveActiveGameplayEffectBySourceEffect(StormEffectClass, 1, PlayerState->GetAbilitySystemComponent());
	}

	if (NewPawnAsFort)
	{
		NewPawnAsFort->SetHealth(100); // needed with server restart player?

		if (Globals::bLateGame)
		{
			NewPawnAsFort->SetShield(100);

			// Start the skydive from the bus, wherever the player decided to jump.
			NewPawnAsFort->TeleportTo(AircraftToJumpFrom->GetActorLocation(), FRotator());
		}

		GrantInventoryOnTeleport(PlayerController);
	}

	// PlayerController->ServerRestartPlayer();
	// return ServerAttemptAircraftJumpOriginal(PC, ClientRotation);
}

void AFortPlayerController::ServerSuicideHook(AFortPlayerController* PlayerController)
{
	LOG_INFO(LogDev, "Suicide!");

	auto Pawn = PlayerController->GetPawn();

	if (!Pawn)
		return;

	// theres some other checks here idk

	if (!Pawn->IsA(AFortPlayerPawn::StaticClass())) // Why FortPlayerPawn? Ask Fortnite
		return;

	// suicide doesn't actually call force kill but its basically the same function

	static auto ForceKillFn = FindObject<UFunction>(L"/Script/FortniteGame.FortPawn.ForceKill"); // exists on 1.2 and 19.10 with same params so I assume it's the same on every other build.

	FGameplayTag DeathReason; // unused on 1.7.2
	AActor* KillerActor = nullptr; // its just 0 in suicide (not really but easiest way to explain it)

	struct { FGameplayTag DeathReason; AController* KillerController; AActor* KillerActor; } AFortPawn_ForceKill_Params{ DeathReason, PlayerController, KillerActor };

	Pawn->ProcessEvent(ForceKillFn, &AFortPawn_ForceKill_Params);

	//PlayerDeathReport->ServerTimeForRespawn && PlayerDeathReport->ServerTimeForResurrect = 0? // I think this is what they do on 1.7.2 I'm too lazy to double check though.
}

void AFortPlayerController::ServerDropAllItemsHook(AFortPlayerController* PlayerController, UFortItemDefinition* IgnoreItemDef)
{
	LOG_INFO(LogDev, "DropAllItems!");
	PlayerController->DropAllItems({ IgnoreItemDef });
}

void AFortPlayerController::ServerCreateBuildingActorHook(UObject* Context, FFrame* Stack, void* Ret)
{
	auto PlayerController = (AFortPlayerController*)Context;

	// if (!PlayerController) // ??
		// return ServerCreateBuildingActorOriginal(Context, Stack, Ret);

	auto WorldInventory = PlayerController->GetWorldInventory();

	if (!WorldInventory)
		return ServerCreateBuildingActorOriginal(Context, Stack, Ret);

	auto PlayerStateAthena = Cast<AFortPlayerStateAthena, false>(PlayerController->GetPlayerState());

	if (!PlayerStateAthena)
		return ServerCreateBuildingActorOriginal(Context, Stack, Ret);

	UClass* BuildingClass = nullptr;
	FVector BuildLocation;
	FRotator BuildRotator;
	bool bMirrored;

	if (Fortnite_Version >= 8.30)
	{
		struct FCreateBuildingActorData { uint32_t BuildingClassHandle; FVector BuildLoc; FRotator BuildRot; bool bMirrored; };
		auto CreateBuildingData = (FCreateBuildingActorData*)Stack->Locals;

		BuildLocation = CreateBuildingData->BuildLoc;
		BuildRotator = CreateBuildingData->BuildRot;
		bMirrored = CreateBuildingData->bMirrored;

		static auto BroadcastRemoteClientInfoOffset = PlayerController->GetOffset("BroadcastRemoteClientInfo");
		UObject* BroadcastRemoteClientInfo = PlayerController->Get(BroadcastRemoteClientInfoOffset);

		static auto RemoteBuildableClassOffset = BroadcastRemoteClientInfo->GetOffset("RemoteBuildableClass");
		BuildingClass = BroadcastRemoteClientInfo->Get<UClass*>(RemoteBuildableClassOffset);
	}
	else
	{
		struct FBuildingClassData { UClass* BuildingClass; int PreviousBuildingLevel; int UpgradeLevel; };
		struct SCBAParams { FBuildingClassData BuildingClassData; FVector BuildLoc; FRotator BuildRot; bool bMirrored; };

		auto Params = (SCBAParams*)Stack->Locals;

		BuildingClass = Params->BuildingClassData.BuildingClass;
		BuildLocation = Params->BuildLoc;
		BuildRotator = Params->BuildRot;
		bMirrored = Params->bMirrored;
	}

	// LOG_INFO(LogDev, "BuildingClass {}", __int64(BuildingClass));

	if (!BuildingClass)
		return ServerCreateBuildingActorOriginal(Context, Stack, Ret);

	auto GameState = Cast<AFortGameStateAthena, false>(Cast<AFortGameMode, false>(GetWorld()->GetGameMode())->GetGameState());

	auto StructuralSupportSystem = GameState->GetStructuralSupportSystem();

	if (StructuralSupportSystem)
	{
		if (!StructuralSupportSystem->IsWorldLocValid(BuildLocation))
		{
			return ServerCreateBuildingActorOriginal(Context, Stack, Ret);
		}
	}

	if (!GameState->IsPlayerBuildableClass(BuildingClass))
	{
		LOG_INFO(LogDev, "Cheater most likely.");
		// PlayerController->GetAnticheatComponent().AddAndCheck(Severity::HIGH);
		return ServerCreateBuildingActorOriginal(Context, Stack, Ret);
	}

	TArray<ABuildingSMActor*> ExistingBuildings;
	char idk;
	static __int64 (*CantBuild)(UObject*, UObject*, FVector, FRotator, char, TArray<ABuildingSMActor*>*, char*) = decltype(CantBuild)(Addresses::CantBuild);
	bool bCanBuild = !CantBuild(GetWorld(), BuildingClass, BuildLocation, BuildRotator, bMirrored, &ExistingBuildings, &idk);

	if (!bCanBuild)
	{
		ExistingBuildings.Free();
		return ServerCreateBuildingActorOriginal(Context, Stack, Ret);
	}

	FTransform Transform{};
	Transform.Translation = BuildLocation;
	Transform.Rotation = BuildRotator.Quaternion();
	Transform.Scale3D = { 1, 1, 1 };

	auto BuildingActor = GetWorld()->SpawnActor<ABuildingSMActor>(BuildingClass, Transform);

	if (!BuildingActor)
	{
		ExistingBuildings.Free();
		return ServerCreateBuildingActorOriginal(Context, Stack, Ret);
	}

	auto MatDefinition = UFortKismetLibrary::K2_GetResourceItemDefinition(BuildingActor->GetResourceType());

	bool bBuildFree = PlayerController->DoesBuildFree();

	// LOG_INFO(LogDev, "MatInstance->GetItemEntry()->GetCount(): {}", MatInstance->GetItemEntry()->GetCount());
	
	if (!bBuildFree)
	{
		int MaterialCost = 10;

		UFortItem* MatInstance = WorldInventory->FindItemInstance(MatDefinition);

		if (!MatInstance || MatInstance->GetItemEntry()->GetCount() < MaterialCost)
		{
			ExistingBuildings.Free();
			BuildingActor->SilentDie();
			return ServerCreateBuildingActorOriginal(Context, Stack, Ret);
		}

		bool bShouldUpdate = false;
		WorldInventory->RemoveItem(MatInstance->GetItemEntry()->GetItemGuid(), &bShouldUpdate, MaterialCost);

		if (bShouldUpdate)
			WorldInventory->Update();
	}

	for (int i = 0; i < ExistingBuildings.Num(); ++i)
	{
		auto ExistingBuilding = ExistingBuildings.At(i);

		ExistingBuilding->K2_DestroyActor();
	}

	ExistingBuildings.Free();

	// BuildingActor->SetCurrentBuildingLevel()
	BuildingActor->SetPlayerPlaced(true);
	BuildingActor->InitializeBuildingActor(PlayerController, BuildingActor, true);
	BuildingActor->SetTeam(PlayerStateAthena->GetTeamIndex()); // required?

	/*

	GET_PLAYLIST(GameState);

	if (CurrentPlaylist)
	{
		// CurrentPlaylist->ApplyModifiersToActor(BuildingActor); // seems automatic
	} */

	return ServerCreateBuildingActorOriginal(Context, Stack, Ret);
}

AActor* AFortPlayerController::SpawnToyInstanceHook(UObject* Context, FFrame* Stack, AActor** Ret)
{
	LOG_INFO(LogDev, "SpawnToyInstance!");

	auto PlayerController = Cast<AFortPlayerController>(Context);

	UClass* ToyClass = nullptr;
	FTransform SpawnPosition;

	Stack->StepCompiledIn(&ToyClass);
	Stack->StepCompiledIn(&SpawnPosition);

	SpawnToyInstanceOriginal(Context, Stack, Ret);

	if (!ToyClass)
		return nullptr;

	auto Params = CreateSpawnParameters(ESpawnActorCollisionHandlingMethod::AdjustIfPossibleButAlwaysSpawn, false, PlayerController);
	auto NewToy = GetWorld()->SpawnActor<AActor>(ToyClass, SpawnPosition, Params);
	// free(Params); // ?

	static auto ActiveToyInstancesOffset = PlayerController->GetOffset("ActiveToyInstances");
	auto& ActiveToyInstances = PlayerController->Get<TArray<AActor*>>(ActiveToyInstancesOffset);
	
	static auto ToySummonCountsOffset = PlayerController->GetOffset("ToySummonCounts");
	auto& ToySummonCounts = PlayerController->Get<TMap<UClass*, int>>(ToySummonCountsOffset);

	// ActiveToyInstances.Add(NewToy);

	*Ret = NewToy;
	return *Ret;
}

void AFortPlayerController::DropSpecificItemHook(UObject* Context, FFrame& Stack, void* Ret)
{
	UFortItemDefinition* DropItemDef = nullptr;

	Stack.StepCompiledIn(&DropItemDef);

	if (!DropItemDef)
		return;

	auto PlayerController = Cast<AFortPlayerController>(Context);

	if (!PlayerController)
		return DropSpecificItemOriginal(Context, Stack, Ret);

	auto WorldInventory = PlayerController->GetWorldInventory();

	if (!WorldInventory)
		return DropSpecificItemOriginal(Context, Stack, Ret);

	auto ItemInstance = WorldInventory->FindItemInstance(DropItemDef);

	if (!ItemInstance)
		return DropSpecificItemOriginal(Context, Stack, Ret);

	PlayerController->ServerAttemptInventoryDropHook(PlayerController, ItemInstance->GetItemEntry()->GetItemGuid(), ItemInstance->GetItemEntry()->GetCount());

	return DropSpecificItemOriginal(Context, Stack, Ret);
}

void AFortPlayerController::ServerAttemptInventoryDropHook(AFortPlayerController* PlayerController, FGuid ItemGuid, int Count)
{
	LOG_INFO(LogDev, "ServerAttemptInventoryDropHook Dropping: {}", Count);

	auto Pawn = PlayerController->GetMyFortPawn();

	if (Count < 0 || !Pawn)
		return;

	if (auto PlayerControllerAthena = Cast<AFortPlayerControllerAthena>(PlayerController))
	{
		if (PlayerControllerAthena->IsInGhostMode())
			return;
	}

	// TODO If the player is in a vehicle and has a vehicle weapon, don't let them drop.

	auto WorldInventory = PlayerController->GetWorldInventory();
	auto ReplicatedEntry = WorldInventory->FindReplicatedEntry(ItemGuid);

	if (!ReplicatedEntry || ReplicatedEntry->GetCount() < Count)
		return;

	auto ItemDefinition = Cast<UFortWorldItemDefinition>(ReplicatedEntry->GetItemDefinition());

	if (!ItemDefinition || !ItemDefinition->CanBeDropped())
		return;

	static auto DropBehaviorOffset = ItemDefinition->GetOffset("DropBehavior", false);

	EWorldItemDropBehavior DropBehavior = DropBehaviorOffset != -1 ? ItemDefinition->GetDropBehavior() : EWorldItemDropBehavior::EWorldItemDropBehavior_MAX;

	if (!ItemDefinition->ShouldIgnoreRespawningOnDrop() && DropBehavior != EWorldItemDropBehavior::DestroyOnDrop)
	{
		PickupCreateData CreateData;
		CreateData.ItemEntry = ReplicatedEntry;
		CreateData.SpawnLocation = Pawn->GetActorLocation();
		CreateData.bToss = true;
		CreateData.OverrideCount = Count;
		CreateData.PawnOwner = Pawn;
		CreateData.bRandomRotation = true;
		CreateData.SourceType = EFortPickupSourceTypeFlag::GetPlayerValue();
		CreateData.bShouldFreeItemEntryWhenDeconstructed = false;

		auto Pickup = AFortPickup::SpawnPickup(CreateData);

		if (!Pickup)
			return;
	}

	bool bShouldUpdate = false;

	if (!WorldInventory->RemoveItem(ItemGuid, &bShouldUpdate, Count, true, DropBehavior == EWorldItemDropBehavior::DropAsPickupDestroyOnEmpty))
		return;

	if (bShouldUpdate)
		WorldInventory->Update();
}

void AFortPlayerController::ServerPlayEmoteItemHook(AFortPlayerController* PlayerController, UObject* EmoteAsset)
{
	auto PlayerState = (AFortPlayerStateAthena*)PlayerController->GetPlayerState();
	auto Pawn = PlayerController->GetPawn();

	if (!EmoteAsset || !PlayerState || !Pawn)
		return;

	auto AbilitySystemComponent = PlayerState->GetAbilitySystemComponent();

	if (!AbilitySystemComponent)
		return;

	UObject* AbilityToUse = nullptr;
	bool bShouldBeAbilityToUse = false;

	static auto AthenaSprayItemDefinitionClass = FindObject<UClass>(L"/Script/FortniteGame.AthenaSprayItemDefinition");
	static auto AthenaToyItemDefinitionClass = FindObject<UClass>(L"/Script/FortniteGame.AthenaToyItemDefinition");
	static auto BGAClass = FindObject<UClass>(L"/Script/Engine.BlueprintGeneratedClass");

	if (EmoteAsset->IsA(AthenaSprayItemDefinitionClass))
	{
		auto SprayGameplayAbilityDefault = FindObject(L"/Game/Abilities/Sprays/GAB_Spray_Generic.Default__GAB_Spray_Generic_C");
		AbilityToUse = SprayGameplayAbilityDefault;
	}

	else if (EmoteAsset->IsA(AthenaToyItemDefinitionClass))
	{
		static auto ToySpawnAbilityOffset = EmoteAsset->GetOffset("ToySpawnAbility");
		auto& ToySpawnAbilitySoft = EmoteAsset->Get<TSoftObjectPtr<UClass>>(ToySpawnAbilityOffset);

		auto ToySpawnAbility = ToySpawnAbilitySoft.Get(BGAClass, true);

		if (ToySpawnAbility)
			AbilityToUse = ToySpawnAbility->CreateDefaultObject();
	}

	// LOG_INFO(LogDev, "Before AbilityToUse: {}", AbilityToUse ? AbilityToUse->GetFullName() : "InvalidObject");

	if (!AbilityToUse)
	{
		static auto EmoteGameplayAbilityDefault = FindObject(L"/Game/Abilities/Emotes/GAB_Emote_Generic.Default__GAB_Emote_Generic_C");
		AbilityToUse = EmoteGameplayAbilityDefault;
	}

	if (!AbilityToUse)
		return;

	static auto AthenaDanceItemDefinitionClass = FindObject<UClass>(L"/Script/FortniteGame.AthenaDanceItemDefinition");

	if (EmoteAsset->IsA(AthenaDanceItemDefinitionClass))
	{
		static auto EmoteAsset_bMovingEmoteOffset = EmoteAsset->GetOffset("bMovingEmote", false);
		static auto bMovingEmoteOffset = Pawn->GetOffset("bMovingEmote", false);

		if (bMovingEmoteOffset != -1 && EmoteAsset_bMovingEmoteOffset != -1)
		{
			static auto bMovingEmoteFieldMask = GetFieldMask(Pawn->GetProperty("bMovingEmote"));
			static auto EmoteAsset_bMovingEmoteFieldMask = GetFieldMask(EmoteAsset->GetProperty("bMovingEmote"));
			Pawn->SetBitfieldValue(bMovingEmoteOffset, bMovingEmoteFieldMask, EmoteAsset->ReadBitfieldValue(EmoteAsset_bMovingEmoteOffset, EmoteAsset_bMovingEmoteFieldMask));
		}

		static auto bMoveForwardOnlyOffset = EmoteAsset->GetOffset("bMoveForwardOnly", false);
		static auto bMovingEmoteForwardOnlyOffset = Pawn->GetOffset("bMovingEmoteForwardOnly", false);

		if (bMovingEmoteForwardOnlyOffset != -1 && bMoveForwardOnlyOffset != -1)
		{
			static auto bMovingEmoteForwardOnlyFieldMask = GetFieldMask(Pawn->GetProperty("bMovingEmoteForwardOnly"));
			static auto bMoveForwardOnlyFieldMask = GetFieldMask(EmoteAsset->GetProperty("bMoveForwardOnly"));
			Pawn->SetBitfieldValue(bMovingEmoteOffset, bMovingEmoteForwardOnlyFieldMask, EmoteAsset->ReadBitfieldValue(bMoveForwardOnlyOffset, bMoveForwardOnlyFieldMask));
		}

		static auto WalkForwardSpeedOffset = EmoteAsset->GetOffset("WalkForwardSpeed", false);
		static auto EmoteWalkSpeedOffset = Pawn->GetOffset("EmoteWalkSpeed", false);

		if (EmoteWalkSpeedOffset != -1 && WalkForwardSpeedOffset != -1)
		{
			Pawn->Get<float>(EmoteWalkSpeedOffset) = EmoteAsset->Get<float>(WalkForwardSpeedOffset);
		}
	}

	int outHandle = 0;

	FGameplayAbilitySpec* Spec = MakeNewSpec((UClass*)AbilityToUse, EmoteAsset, true);

	if (!Spec)
		return;

	static unsigned int* (*GiveAbilityAndActivateOnce)(UAbilitySystemComponent* ASC, int* outHandle, __int64 Spec, FGameplayEventData* TriggerEventData) = decltype(GiveAbilityAndActivateOnce)(Addresses::GiveAbilityAndActivateOnce); // EventData is only on ue500?

	if (GiveAbilityAndActivateOnce)
	{
		GiveAbilityAndActivateOnce(AbilitySystemComponent, &outHandle, __int64(Spec), nullptr);
	}
}

void AFortPlayerController::ServerPlaySprayItemHook(AFortPlayerController* PlayerController, UAthenaSprayItemDefinition* SprayAsset)
{
	PlayerController->ServerPlayEmoteItemHook(PlayerController, SprayAsset);
}

uint8 ToDeathCause(const FGameplayTagContainer& TagContainer, bool bWasDBNO = false, AFortPawn* Pawn = nullptr)
{
	static auto ToDeathCauseFn = FindObject<UFunction>(L"/Script/FortniteGame.FortPlayerStateAthena.ToDeathCause");

	if (ToDeathCauseFn)
	{
		struct
		{
			FGameplayTagContainer                       InTags;                                                   // (ConstParm, Parm, OutParm, ReferenceParm, NativeAccessSpecifierPublic)
			bool                                               bWasDBNO;                                                 // (Parm, ZeroConstructor, IsPlainOldData, NoDestructor, HasGetValueTypeHash, NativeAccessSpecifierPublic)
			uint8_t                                        ReturnValue;                                              // (Parm, OutParm, ZeroConstructor, ReturnParm, IsPlainOldData, NoDestructor, HasGetValueTypeHash, NativeAccessSpecifierPublic)
		} AFortPlayerStateAthena_ToDeathCause_Params{ TagContainer, bWasDBNO };

		AFortPlayerStateAthena::StaticClass()->ProcessEvent(ToDeathCauseFn, &AFortPlayerStateAthena_ToDeathCause_Params);

		return AFortPlayerStateAthena_ToDeathCause_Params.ReturnValue;
	}

	static bool bHaveFoundAddress = false;

	static uint64 Addr = 0;

	if (!bHaveFoundAddress)
	{
		bHaveFoundAddress = true;

		if (Engine_Version == 419)
			Addr = Memcury::Scanner::FindPattern("48 89 5C 24 ? 48 89 6C 24 ? 48 89 74 24 ? 57 48 83 EC 20 41 0F B6 F8 48 8B DA 48 8B F1 E8 ? ? ? ? 33 ED").Get();
		if (Engine_Version == 420)
			Addr = Memcury::Scanner::FindPattern("48 89 5C 24 ? 48 89 74 24 ? 57 48 83 EC 20 0F B6 FA 48 8B D9 E8 ? ? ? ? 33 F6 48 89 74 24").Get();
		if (Engine_Version == 421) // 5.1
			Addr = Memcury::Scanner::FindPattern("48 89 5C 24 ? 48 89 74 24 ? 57 48 83 EC 20 0F B6 FA 48 8B D9 E8 ? ? ? ? 33").Get();

		if (!Addr)
		{
			LOG_WARN(LogPlayer, "Failed to find ToDeathCause address!");
			return 0;
		}
	}

	if (!Addr)
	{
		return 0;
	}

	if (Engine_Version == 419)
	{
		static uint8(*sub_7FF7AB499410)(AFortPawn* Pawn, FGameplayTagContainer TagContainer, char bWasDBNOIg) = decltype(sub_7FF7AB499410)(Addr);
		return sub_7FF7AB499410(Pawn, TagContainer, bWasDBNO);
	}

	static uint8 (*sub_7FF7AB499410)(FGameplayTagContainer TagContainer, char bWasDBNOIg) = decltype(sub_7FF7AB499410)(Addr);
	return sub_7FF7AB499410(TagContainer, bWasDBNO);
}

DWORD WINAPI RestartThread(LPVOID)
{
	// We should probably use unreal engine's timing system for this.
	// There is no way to restart that I know of without closing the connection to the clients.

	bIsInAutoRestart = true;

	float SecondsBeforeRestart = 10;
	Sleep(SecondsBeforeRestart * 1000);

	LOG_INFO(LogDev, "Auto restarting!");

	Restart();

	bIsInAutoRestart = false;

	return 0;
}

void AFortPlayerController::ClientOnPawnDiedHook(AFortPlayerController* PlayerController, void* DeathReport)
{
	auto GameState = Cast<AFortGameStateAthena>(((AFortGameMode*)GetWorld()->GetGameMode())->GetGameState());
	auto DeadPawn = Cast<AFortPlayerPawn>(PlayerController->GetPawn());
	auto DeadPlayerState = Cast<AFortPlayerStateAthena>(PlayerController->GetPlayerState());
	auto KillerPawn = Cast<AFortPlayerPawn>(*(AFortPawn**)(__int64(DeathReport) + MemberOffsets::DeathReport::KillerPawn));
	auto KillerPlayerState = Cast<AFortPlayerStateAthena>(*(AFortPlayerState**)(__int64(DeathReport) + MemberOffsets::DeathReport::KillerPlayerState));

	if (!DeadPawn || !GameState || !DeadPlayerState)
		return ClientOnPawnDiedOriginal(PlayerController, DeathReport);

	auto DeathLocation = DeadPawn->GetActorLocation();

	static auto FallDamageEnumValue = 1;

	uint8_t DeathCause = 0;

	if (Fortnite_Version > 1.8 || Fortnite_Version == 1.11)
	{
		auto DeathInfo = DeadPlayerState->GetDeathInfo(); // Alloc<void>(DeathInfoStructSize);
		DeadPlayerState->ClearDeathInfo();

		auto/*&*/ Tags = MemberOffsets::FortPlayerPawn::CorrectTags == 0 ? FGameplayTagContainer()
			: DeadPawn->Get<FGameplayTagContainer>(MemberOffsets::FortPlayerPawn::CorrectTags);
		// *(FGameplayTagContainer*)(__int64(DeathReport) + MemberOffsets::DeathReport::Tags);

		// LOG_INFO(LogDev, "Tags: {}", Tags.ToStringSimple(true));

		DeathCause = ToDeathCause(Tags, false, DeadPawn); // DeadPawn->IsDBNO() ??

		FGameplayTagContainer CopyTags;

		for (int i = 0; i < Tags.GameplayTags.Num(); ++i)
		{
			CopyTags.GameplayTags.Add(Tags.GameplayTags.at(i));
		}

		for (int i = 0; i < Tags.ParentTags.Num(); ++i)
		{
			CopyTags.ParentTags.Add(Tags.ParentTags.at(i));
		}

		LOG_INFO(LogDev, "DeathCause: {}", (int)DeathCause);
		LOG_INFO(LogDev, "DeadPawn->IsDBNO(): {}", DeadPawn->IsDBNO());
		LOG_INFO(LogDev, "KillerPlayerState: {}", __int64(KillerPlayerState));

		*(bool*)(__int64(DeathInfo) + MemberOffsets::DeathInfo::bDBNO) = DeadPawn->IsDBNO();
		*(uint8*)(__int64(DeathInfo) + MemberOffsets::DeathInfo::DeathCause) = DeathCause;

		auto FinisherOrDowner = KillerPlayerState ? KillerPlayerState : DeadPlayerState;;

		if (MemberOffsets::DeathInfo::bIsWeakFinisherOrDowner)
		{
			TWeakObjectPtr<AActor> WeakFinisherOrDowner{};
			WeakFinisherOrDowner.ObjectIndex = FinisherOrDowner->InternalIndex;
			WeakFinisherOrDowner.ObjectSerialNumber = GetItemByIndex(FinisherOrDowner->InternalIndex)->SerialNumber;
		}
		else
			*(AActor**)(__int64(DeathInfo) + MemberOffsets::DeathInfo::FinisherOrDowner) = FinisherOrDowner;

		if (MemberOffsets::DeathInfo::DeathLocation != -1)
			*(FVector*)(__int64(DeathInfo) + MemberOffsets::DeathInfo::DeathLocation) = DeathLocation;

		if (MemberOffsets::DeathInfo::DeathTags != -1)
			*(FGameplayTagContainer*)(__int64(DeathInfo) + MemberOffsets::DeathInfo::DeathTags) = CopyTags;

		if (MemberOffsets::DeathInfo::bInitialized != -1)
			*(bool*)(__int64(DeathInfo) + MemberOffsets::DeathInfo::bInitialized) = true;

		if (DeathCause == FallDamageEnumValue)
		{
			if (MemberOffsets::FortPlayerPawnAthena::LastFallDistance != -1)
				*(float*)(__int64(DeathInfo) + MemberOffsets::DeathInfo::Distance) = DeadPawn->Get<float>(MemberOffsets::FortPlayerPawnAthena::LastFallDistance);
		}
		else
		{
			if (MemberOffsets::DeathInfo::Distance != -1)
				*(float*)(__int64(DeathInfo) + MemberOffsets::DeathInfo::Distance) = KillerPawn ? KillerPawn->GetDistanceTo(DeadPawn) : 0;
		}

		if (MemberOffsets::FortPlayerState::PawnDeathLocation != -1)
			DeadPlayerState->Get<FVector>(MemberOffsets::FortPlayerState::PawnDeathLocation) = DeathLocation;

		static auto OnRep_DeathInfoFn = FindObject<UFunction>(L"/Script/FortniteGame.FortPlayerStateAthena.OnRep_DeathInfo");

		if (OnRep_DeathInfoFn)
		{
			DeadPlayerState->ProcessEvent(OnRep_DeathInfoFn);
		}

		if (KillerPlayerState && KillerPlayerState != DeadPlayerState)
		{
			if (MemberOffsets::FortPlayerStateAthena::KillScore != -1)
				KillerPlayerState->Get<int>(MemberOffsets::FortPlayerStateAthena::KillScore)++;

			if (MemberOffsets::FortPlayerStateAthena::TeamKillScore != -1)
				KillerPlayerState->Get<int>(MemberOffsets::FortPlayerStateAthena::TeamKillScore)++;

			KillerPlayerState->ClientReportKill(DeadPlayerState);

			// KillerPlayerState->OnRep_Kills();

			if (AmountOfHealthSiphon > 0)
			{
				auto KillerAbilityComp = KillerPlayerState->GetAbilitySystemComponent();

				if (KillerAbilityComp)
				{
					auto ActivatableAbilities = KillerAbilityComp->GetActivatableAbilities();
					auto& Items = ActivatableAbilities->GetItems();
					for (size_t i = 0; i < Items.Num(); ++i)
					{
						auto& Item = Items.At(i, FGameplayAbilitySpec::GetStructSize());
						auto Ability = Item.GetAbility();
						if (Ability && Ability->ClassPrivate && Ability->ClassPrivate->GetName().contains("Siphon"))
						{
							FGameplayTag Tag{};
							Tag.TagName = UKismetStringLibrary::Conv_StringToName(TEXT("GameplayCue.Shield.PotionConsumed"));

							auto NetMulticast_InvokeGameplayCueAdded = FindObject<UFunction>(L"/Script/GameplayAbilities.AbilitySystemComponent.NetMulticast_InvokeGameplayCueAdded");
							auto NetMulticast_InvokeGameplayCueExecuted = FindObject<UFunction>(L"/Script/GameplayAbilities.AbilitySystemComponent.NetMulticast_InvokeGameplayCueExecuted");

							if (!NetMulticast_InvokeGameplayCueAdded || !NetMulticast_InvokeGameplayCueExecuted)
								break;

							static auto GameplayCueTagOffsetAdded = NetMulticast_InvokeGameplayCueAdded->GetOffsetFunc("GameplayCueTag");
							static auto GameplayCueTagOffsetExecuted = NetMulticast_InvokeGameplayCueExecuted->GetOffsetFunc("GameplayCueTag");
							static auto PredictionKeyOffsetAdded = NetMulticast_InvokeGameplayCueAdded->GetOffsetFunc("PredictionKey");

							auto AddedParams = Alloc<void>(NetMulticast_InvokeGameplayCueAdded->GetPropertiesSize());
							auto ExecutedParams = Alloc<void>(NetMulticast_InvokeGameplayCueExecuted->GetPropertiesSize());

							if (!AddedParams || !ExecutedParams)
								break;

							*(FGameplayTag*)(int64(AddedParams) + GameplayCueTagOffsetAdded) = Tag;
							*(FGameplayTag*)(int64(ExecutedParams) + GameplayCueTagOffsetExecuted) = Tag;
							//(FPredictionKey*)(int64(AddedParams) + PredictionKeyOffsetAdded) = Tag;

							KillerAbilityComp->ProcessEvent(NetMulticast_InvokeGameplayCueAdded, AddedParams);
							KillerAbilityComp->ProcessEvent(NetMulticast_InvokeGameplayCueExecuted, ExecutedParams);

							break;
						}
					}
				}
			}
		}

		// LOG_INFO(LogDev, "Reported kill.");

		if (AmountOfHealthSiphon > 0)
		{
			if (KillerPawn && KillerPawn != DeadPawn)
			{
				float Health = KillerPawn->GetHealth();
				float Shield = KillerPawn->GetShield();

				int MaxHealth = 100;
				int MaxShield = 100;
				int AmountGiven = 0;
				/*
				int ShieldGiven = 0;
				int HealthGiven = 0;
				*/

				if ((MaxHealth - Health) > 0)
				{
					int AmountToGive = MaxHealth - Health >= AmountOfHealthSiphon ? AmountOfHealthSiphon : MaxHealth - Health;
					KillerPawn->SetHealth(Health + AmountToGive);
					AmountGiven += AmountToGive;
				}

				if ((MaxShield - Shield) > 0 && AmountGiven < AmountOfHealthSiphon)
				{
					int AmountToGive = MaxShield - Shield >= AmountOfHealthSiphon ? AmountOfHealthSiphon : MaxShield - Shield;
					AmountToGive -= AmountGiven;

					if (AmountToGive > 0)
					{
						KillerPawn->SetShield(Shield + AmountToGive);
						AmountGiven += AmountToGive;
					}
				}
				
				if (AmountGiven > 0)
				{

				}
			}
		}
	}

	bool bIsRespawningAllowed = GameState->IsRespawningAllowed(DeadPlayerState);

	bool bDropInventory = true;

	LoopMutators([&](AFortAthenaMutator* Mutator)
		{
			if (auto FortAthenaMutator_InventoryOverride = Cast<AFortAthenaMutator_InventoryOverride>(Mutator))
			{
				if (FortAthenaMutator_InventoryOverride->GetDropAllItemsOverride(DeadPlayerState->GetTeamIndex()) == EAthenaLootDropOverride::ForceKeep)
				{
					bDropInventory = false;
				}
			}
		}
	);

	if (bDropInventory
		&& !bIsRespawningAllowed
		)
	{
		auto WorldInventory = PlayerController->GetWorldInventory();

		if (WorldInventory)
		{
			auto& ItemInstances = WorldInventory->GetItemList().GetItemInstances();

			std::vector<std::pair<FGuid, int>> GuidAndCountsToRemove;

			for (int i = 0; i < ItemInstances.Num(); ++i)
			{
				auto ItemInstance = ItemInstances.at(i);

				// LOG_INFO(LogDev, "[{}/{}] CurrentItemInstance {}", i, ItemInstances.Num(), __int64(ItemInstance));

				if (!ItemInstance)
					continue;

				auto ItemEntry = ItemInstance->GetItemEntry();
				auto WorldItemDefinition = Cast<UFortWorldItemDefinition>(ItemEntry->GetItemDefinition());

				// LOG_INFO(LogDev, "[{}/{}] WorldItemDefinition {}", i, ItemInstances.Num(), WorldItemDefinition ? WorldItemDefinition->GetFullName() : "InvalidObject");

				if (!WorldItemDefinition)
					continue;

				auto ShouldBeDropped = WorldItemDefinition->CanBeDropped(); // WorldItemDefinition->ShouldDropOnDeath();

				// LOG_INFO(LogDev, "[{}/{}] ShouldBeDropped {}", i, ItemInstances.Num(), ShouldBeDropped);

				if (!ShouldBeDropped)
					continue;

				PickupCreateData CreateData;
				CreateData.PawnOwner = DeadPawn;
				CreateData.bToss = true;
				CreateData.ItemEntry = ItemEntry;
				CreateData.SourceType = EFortPickupSourceTypeFlag::GetPlayerValue();
				CreateData.Source = EFortPickupSpawnSource::GetPlayerEliminationValue();
				CreateData.SpawnLocation = DeathLocation;

				AFortPickup::SpawnPickup(CreateData);

				GuidAndCountsToRemove.push_back({ ItemEntry->GetItemGuid(), ItemEntry->GetCount() });
				// WorldInventory->RemoveItem(ItemEntry->GetItemGuid(), nullptr, ItemEntry->GetCount());
			}

			for (auto& Pair : GuidAndCountsToRemove)
			{
				WorldInventory->RemoveItem(Pair.first, nullptr, Pair.second, true);
			}

			WorldInventory->Update();
		}
	}

	if (!bIsRespawningAllowed)
	{
		auto GameMode = Cast<AFortGameModeAthena>(GetWorld()->GetGameMode());

		LOG_INFO(LogDev, "PlayersLeft: {} IsDBNO: {}", GameState->GetPlayersLeft(), DeadPawn->IsDBNO());

		if (!DeadPawn->IsDBNO())
		{
			if (bHandleDeath)
			{
				if (Fortnite_Version > 1.8 || Fortnite_Version == 1.11)
				{
					static void (*RemoveFromAlivePlayers)(AFortGameModeAthena * GameMode, AFortPlayerController * PlayerController, APlayerState * PlayerState, APawn * FinisherPawn,
						UFortWeaponItemDefinition * FinishingWeapon, uint8_t DeathCause, char a7)
						= decltype(RemoveFromAlivePlayers)(Addresses::RemoveFromAlivePlayers);

					AActor* DamageCauser = *(AActor**)(__int64(DeathReport) + MemberOffsets::DeathReport::DamageCauser);
					UFortWeaponItemDefinition* KillerWeaponDef = nullptr;

					static auto FortProjectileBaseClass = FindObject<UClass>(L"/Script/FortniteGame.FortProjectileBase");

					if (DamageCauser)
					{
						if (DamageCauser->IsA(FortProjectileBaseClass))
						{
							auto Owner = Cast<AFortWeapon>(DamageCauser->GetOwner());
							KillerWeaponDef = Owner->IsValidLowLevel() ? Owner->GetWeaponData() : nullptr; // I just added the IsValidLowLevel check because what if the weapon destroys (idk)?
						}
						if (auto Weapon = Cast<AFortWeapon>(DamageCauser))
						{
							KillerWeaponDef = Weapon->GetWeaponData();
						}
					}

					RemoveFromAlivePlayers(GameMode, PlayerController, KillerPlayerState == DeadPlayerState ? nullptr : KillerPlayerState, KillerPawn, KillerWeaponDef, DeathCause, 0);

					/*

					// We need to check if their entire team is dead then I think we send it????

					auto DeadControllerAthena = Cast<AFortPlayerControllerAthena>(PlayerController);

					if (DeadControllerAthena && FAthenaMatchTeamStats::GetStruct())
					{
						auto MatchReport = DeadControllerAthena->GetMatchReport();

						LOG_INFO(LogDev, "MatchReport: {}", __int64(MatchReport));

						if (MatchReport)
						{
							MatchReport->GetTeamStats()->GetPlace() = DeadPlayerState->GetPlace();
							MatchReport->GetTeamStats()->GetTotalPlayers() = AmountOfPlayersWhenBusStart; // hmm
							MatchReport->HasTeamStats() = true;

							DeadControllerAthena->ClientSendTeamStatsForPlayer(MatchReport->GetTeamStats());
						}
					}

					*/

					LOG_INFO(LogDev, "Removed!");
				}

				// LOG_INFO(LogDev, "KillerPlayerState->Place: {}", KillerPlayerState ? KillerPlayerState->GetPlace() : -1);

				LOG_INFO(LogDev, "TeamsLeft: {}", GameState->GetTeamsLeft()); // Important for launcher don't remove!
			}
		}

		if (Fortnite_Version < 6) // Spectating (is this the actual build or is it like 6.10 when they added it auto).
		{
			if (GameState->GetGamePhase() > EAthenaGamePhase::Warmup)
			{
				static auto bAllowSpectateAfterDeathOffset = GameMode->GetOffset("bAllowSpectateAfterDeath");
				bool bAllowSpectate = GameMode->Get<bool>(bAllowSpectateAfterDeathOffset);

				LOG_INFO(LogDev, "bAllowSpectate: {}", bAllowSpectate);

				if (bAllowSpectate)
				{
					LOG_INFO(LogDev, "Starting Spectating!");

					static auto PlayerToSpectateOnDeathOffset = PlayerController->GetOffset("PlayerToSpectateOnDeath");
					PlayerController->Get<APawn*>(PlayerToSpectateOnDeathOffset) = KillerPawn;

					UKismetSystemLibrary::K2_SetTimer(PlayerController, L"SpectateOnDeath", 5.f, false); // Soo proper its scary
				}
			}
		}

		if (Fortnite_Version >= 15) // dk if this is correct
		{
			PlayerController->GetStateName() = UKismetStringLibrary::Conv_StringToName(L"Spectating");
		}

		if (IsRestartingSupported() && Globals::bAutoRestart && !bIsInAutoRestart)
		{
			// wht

			if (GameState->GetGamePhase() > EAthenaGamePhase::Warmup)
			{
				auto AllPlayerStates = UGameplayStatics::GetAllActorsOfClass(GetWorld(), AFortPlayerStateAthena::StaticClass());

				bool bDidSomeoneWin = AllPlayerStates.Num() == 0;

				for (int i = 0; i < AllPlayerStates.Num(); ++i)
				{
					auto CurrentPlayerState = (AFortPlayerStateAthena*)AllPlayerStates.at(i);

					if (CurrentPlayerState->GetPlace() <= 1)
					{
						bDidSomeoneWin = true;
						break;
					}
				}

				// LOG_INFO(LogDev, "bDidSomeoneWin: {}", bDidSomeoneWin);

				// if (GameState->GetGamePhase() == EAthenaGamePhase::EndGame)
				if (bDidSomeoneWin)
				{
					CreateThread(0, 0, RestartThread, 0, 0, 0);
				}
			}
		}
	}

	if (DeadPlayerState->IsBot())
	{
		// AllPlayerBotsToTick.remov3lbah
	}

	DeadPlayerState->EndDBNOAbilities();

	return ClientOnPawnDiedOriginal(PlayerController, DeathReport);
}

void AFortPlayerController::ServerBeginEditingBuildingActorHook(AFortPlayerController* PlayerController, ABuildingSMActor* BuildingActorToEdit)
{
	DEBUG_LOG_INFO(LogDev, "\n[Begin START]!");

	if (!BuildingActorToEdit || !BuildingActorToEdit->IsPlayerPlaced()) // We need more checks.
		return;

	auto Pawn = PlayerController->GetMyFortPawn();

	if (!Pawn)
		return;

	auto PlayerState = PlayerController->GetPlayerState();

	if (!PlayerState)
		return;

	auto WorldInventory = PlayerController->GetWorldInventory();

	if (!WorldInventory)
		return;

	static auto EditToolDef = FindObject<UFortWeaponItemDefinition>(L"/Game/Items/Weapons/BuildingTools/EditTool.EditTool");

	auto EditToolInstance = WorldInventory->FindItemInstance(EditToolDef);

	if (!EditToolInstance)
		return;

	Pawn->EquipWeaponDefinition(EditToolDef, EditToolInstance->GetItemEntry()->GetItemGuid());

	auto EditTool = Cast<AFortWeap_EditingTool>(Pawn->GetCurrentWeapon());
	DEBUG_LOG_INFO(LogDev, "[Begin {}] EditTool: {}!", BuildingActorToEdit->GetFullName(), __int64(EditTool));

	if (!EditTool)
		return;

	EditTool->GetEditActor() = BuildingActorToEdit;
	EditTool->OnRep_EditActor();

	BuildingActorToEdit->SetEditingPlayer(PlayerState);

	DEBUG_LOG_INFO(LogDev, "[Begin] Updating Editing player to: {}!", __int64(PlayerState));
}

void AFortPlayerController::ServerEditBuildingActorHook(UObject* Context, FFrame& Stack, void* Ret)
{
	DEBUG_LOG_INFO(LogDev, "\n[Edit START]!");

	auto PlayerController = (AFortPlayerController*)Context;

	auto PlayerState = (AFortPlayerState*)PlayerController->GetPlayerState();

	auto Params = Stack.Locals;

	static auto RotationIterationsOffset = FindOffsetStruct("/Script/FortniteGame.FortPlayerController.ServerEditBuildingActor", "RotationIterations");
	static auto NewBuildingClassOffset = FindOffsetStruct("/Script/FortniteGame.FortPlayerController.ServerEditBuildingActor", "NewBuildingClass");
	static auto BuildingActorToEditOffset = FindOffsetStruct("/Script/FortniteGame.FortPlayerController.ServerEditBuildingActor", "BuildingActorToEdit");
	static auto bMirroredOffset = FindOffsetStruct("/Script/FortniteGame.FortPlayerController.ServerEditBuildingActor", "bMirrored");

	auto BuildingActorToEdit = *(ABuildingSMActor**)(__int64(Params) + BuildingActorToEditOffset);
	auto NewBuildingClass = *(UClass**)(__int64(Params) + NewBuildingClassOffset);
	int RotationIterations = Fortnite_Version < 8.30 ? *(int*)(__int64(Params) + RotationIterationsOffset) : (int)(*(uint8*)(__int64(Params) + RotationIterationsOffset));
	auto bMirrored = *(char*)(__int64(Params) + bMirroredOffset);

	// LOG_INFO(LogDev, "RotationIterations: {}", RotationIterations);

	if (!BuildingActorToEdit || !NewBuildingClass || BuildingActorToEdit->IsDestroyed() || BuildingActorToEdit->GetEditingPlayer() != PlayerState)
	{
		// LOG_INFO(LogDev, "Cheater?");
		// LOG_INFO(LogDev, "BuildingActorToEdit->GetEditingPlayer(): {} PlayerState: {} NewBuildingClass: {} BuildingActorToEdit: {}", BuildingActorToEdit ? __int64(BuildingActorToEdit->GetEditingPlayer()) : -1, __int64(PlayerState), __int64(NewBuildingClass), __int64(BuildingActorToEdit));
		return ServerEditBuildingActorOriginal(Context, Stack, Ret);
	}

	// if (!PlayerState || PlayerState->GetTeamIndex() != BuildingActorToEdit->GetTeamIndex()) 
		//return ServerEditBuildingActorOriginal(Context, Frame, Ret);

	if (Fortnite_Version >= 8 && Fortnite_Version < 11) // uhhmmm
	  BuildingActorToEdit->SetEditingPlayer(nullptr);

	static ABuildingSMActor* (*BuildingSMActorReplaceBuildingActor)(ABuildingSMActor*, __int64, UClass*, int, int, uint8_t, AFortPlayerController*) =
		decltype(BuildingSMActorReplaceBuildingActor)(Addresses::ReplaceBuildingActor);

	if (auto BuildingActor = BuildingSMActorReplaceBuildingActor(BuildingActorToEdit, 1, NewBuildingClass,
		BuildingActorToEdit->GetCurrentBuildingLevel(), RotationIterations, bMirrored, PlayerController))
	{
		BuildingActor->SetPlayerPlaced(true);
	}

	if (Fortnite_Version >= 11)
	{
		BuildingActorToEdit->SetEditingPlayer(nullptr);
		auto Pawn = PlayerController->GetMyFortPawn();

		if (!Pawn)
			return ServerEditBuildingActorOriginal(Context, Stack, Ret);

		static auto EditToolDef = FindObject<UFortWeaponItemDefinition>(L"/Game/Items/Weapons/BuildingTools/EditTool.EditTool");

		auto WorldInventory = PlayerController->GetWorldInventory();

		if (!WorldInventory)
			return ServerEditBuildingActorOriginal(Context, Stack, Ret);

		auto EditToolInstance = WorldInventory->FindItemInstance(EditToolDef);

		if (!EditToolInstance)
			return ServerEditBuildingActorOriginal(Context, Stack, Ret);

		Pawn->EquipWeaponDefinition(EditToolDef, EditToolInstance->GetItemEntry()->GetItemGuid());

		auto EditTool = Cast<AFortWeap_EditingTool>(Pawn->GetCurrentWeapon());
		DEBUG_LOG_INFO(LogDev, "[Edit] New Equipped EditTool: {}", __int64(EditTool));

		if (EditTool)
		{
			EditTool->GetEditActor() = nullptr;
		}
	}

	return ServerEditBuildingActorOriginal(Context, Stack, Ret);
}

void AFortPlayerController::ServerEndEditingBuildingActorHook(AFortPlayerController* PlayerController, ABuildingSMActor* BuildingActorToStopEditing)
{
	DEBUG_LOG_INFO(LogDev, "\n[End START] [{}] ServerEndEditingBuildingActorHook EditiNgplAyer: {}!", BuildingActorToStopEditing ? BuildingActorToStopEditing->GetName() : "NULL", BuildingActorToStopEditing ? __int64(BuildingActorToStopEditing->GetEditingPlayer()) : -1);
	auto Pawn = PlayerController->GetMyFortPawn();

	if (!BuildingActorToStopEditing || !Pawn
		|| BuildingActorToStopEditing->GetEditingPlayer() != PlayerController->GetPlayerState()
		|| BuildingActorToStopEditing->IsDestroyed())
		return;

	BuildingActorToStopEditing->SetEditingPlayer(nullptr);

	static auto EditToolDef = FindObject<UFortWeaponItemDefinition>(L"/Game/Items/Weapons/BuildingTools/EditTool.EditTool");

	auto WorldInventory = PlayerController->GetWorldInventory();

	if (!WorldInventory)
		return;

	auto EditToolInstance = WorldInventory->FindItemInstance(EditToolDef);

	if (!EditToolInstance)
		return;

	auto OldWep = Pawn->GetCurrentWeapon();
	DEBUG_LOG_INFO(LogDev, "[End] EditTool Equipped BEFORE: {} (name: {})", __int64(Cast<AFortWeap_EditingTool>(OldWep)), OldWep ? OldWep->GetFullName() : "NULL");

	if (Fortnite_Version >= 11)
	{
		Pawn->EquipWeaponDefinition(EditToolDef, EditToolInstance->GetItemEntry()->GetItemGuid());
	}

	auto EditTool = Cast<AFortWeap_EditingTool>(Pawn->GetCurrentWeapon());
	DEBUG_LOG_INFO(LogDev, "[End] EditTool Equipped AFTER: {}", __int64(EditTool));

	if (EditTool)
	{
		EditTool->GetEditActor() = nullptr;
		EditTool->OnRep_EditActor();
	}
}