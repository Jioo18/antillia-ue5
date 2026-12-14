#include "Modules/ModuleManager.h"
#include "ProceduralMeshComponent.h"
#include "UObject/UnrealType.h"

// Schiffe, Haefen und Gelaende sind prozedural und werden beim Laden (Bauskript im Editor, BeginPlay im Spiel) neu gebaut.
// Ihre Netze mitzuspeichern machte die Karten riesig (Testkarte 384 MB, Karibik 78 MB). Darum die Netzdaten des
// ProceduralMeshComponent nicht serialisieren.
class FAntilliaModule : public FDefaultGameModuleImpl
{
public:
	virtual void StartupModule() override
	{
		for (const TCHAR* Name : { TEXT("ProcMeshSections"), TEXT("ProcMeshBodySetup") })
		{
			if (FProperty* Prop = FindFProperty<FProperty>(UProceduralMeshComponent::StaticClass(), Name))
			{
				Prop->SetPropertyFlags(CPF_Transient);
			}
		}
	}
};

IMPLEMENT_PRIMARY_GAME_MODULE(FAntilliaModule, Antillia, "Antillia");
