#pragma once
#include <string>
namespace Script { class CStruct; }
namespace SourcePort {
struct GameLaunchPaths {std::string root,data,saves,journal;};
bool ResolveGameLaunchPaths(const char* executable,const char* fallback,GameLaunchPaths&);
void ConfigureGameLaunchPaths(int argc,char** argv);
const char* StartupSaveName();
bool SkipOpeningMovies();
bool PerformanceRouteEnabled();
bool HideVancouverAmbient();
bool OldFreeSkate();
bool ReducedNewScenery();
bool FullOldFreeSkate();
bool OldFreeSkateAmbientDisabled();
bool FreeSkateLevelMenuOverride(unsigned script, unsigned game_type, bool career, bool network);
bool OmitSceneryScript(unsigned checksum);
bool OmitAmbientNode(Script::CStruct* node);
bool IsAmbientModelPath(const char* name);
bool CompareVancouverAmbient();
bool CompareCityOptions();
bool MoscowTurnTrial();
bool CompareStereoCityTurns();
bool CompareSourceStrips();
bool CompareManhattanFrame();
bool CityTailTrial();
const char* DenseDrawScene();
bool DenseWallReference();
bool UseDenseWalls(bool level_default,unsigned step);
bool KeepTurnBuffers();
bool OmitTurnEffects(unsigned step);
bool CompareCityCpu();
bool CityCpuFast(unsigned step);
bool CompareFrameOverlap();
bool FrameOverlapEnabled(unsigned step);
unsigned ManhattanFrameOptions(unsigned step);
bool SourceStripsEnabled(unsigned step);
int FreeSkateTrialLevel();
bool ManhattanTurnTrial();
bool UseOptimizedFramePath(unsigned step);
enum TurnOption : unsigned { CacheAdmission=1, OpaqueGroups=2, AudioMix=4, SharedPose=8 };
unsigned TurnOptions(unsigned step);
bool ReuseStaticPrefix();
bool DistantPedPoses();
bool GpuSkinningEnabled();
bool TestPlayerSkinning();
bool EarlyGeometryEnabled();
bool CpuMeshCacheEnabled();
void LoadStartupSaveWhenReady();
}
