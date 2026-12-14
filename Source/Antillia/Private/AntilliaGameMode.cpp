#include "AntilliaGameMode.h"
#include "AntilliaShip.h"
#include "AntilliaHUD.h"

AAntilliaGameMode::AAntilliaGameMode()
{
	// Im Level platziertes Schiff wird automatisch uebernommen (AutoPossessPlayer).
	// Ohne Schiff im Level wird ein Standard-Schiff gespawnt.
	DefaultPawnClass = AAntilliaShip::StaticClass();
	HUDClass = AAntilliaHUD::StaticClass();
}
