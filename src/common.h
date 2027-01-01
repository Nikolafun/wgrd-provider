// Shared helpers. No mod data lives in the DLL: units come from the mod's NDF data, runways from the files in wgrd_data.
#pragma once
#include <windows.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>
void Log(const char* format, ...);
bool Rd(DWORD address, void* out, SIZE_T bytes);
void Profile(); // profile.cpp
bool Beside(const wchar_t* name, wchar_t* path); // full path of a file next to the game, path holds MAX_PATH letters
bool SwapCall(DWORD at, DWORD want, void* hook);  // retargets one checked call instruction
bool Swap(DWORD slot, DWORD want, void* hook, const char* what); // replaces one checked function pointer

// One small text file: "word word ...\n", # starts a comment. Returns the number of characters, 0 if the file is missing.
int ReadData(const wchar_t* name, char* text, int size);
// Splits the next line into words. Returns the word count, or -1 at the end of the text.
int NextLine(char*& at, char** word, int most);
bool Number(const char* word, int& value);            // plain decimal integer
bool Hex(const char* word, BYTE* out, int bytes);     // exactly 2 * bytes hex digits

bool SoundKey(const MSG& m); bool RulerKey(const MSG& m); void SoundDraw(DWORD to); void SoundStart(); // the soundpad, see sounds.cpp
bool MenuStart(); // needs the two films in wgrd_data
bool MenuDraw(DWORD box); // for every container that is drawn; true: a box of the main menu
bool LoadoutsStart(); // false: no data file, or it is not valid. Nothing was changed then.
bool AirfieldStart();
int UnitSide(DWORD unit); /* of a kind of unit: 0 NATO, 1 the East, -1 unknown */ bool PlaceUnit(DWORD id, float x, float y); /* armory only */ bool ShowroomStart(); bool InArmory(); bool ArmoryPlace(float x, float y); bool Comparing(); // two units stand side by side
void Words(DWORD to, float x, float y, float dot, const char* text, DWORD color); void Bar(DWORD to, float x0, float y0, float x1, float y1, DWORD color); void CheckStart(); void CheckDraw(DWORD to, const float* button); void MenuInfo(DWORD box, DWORD to); // files and code in the main menu, see check.cpp
bool WeatherStart(); void WeatherOptions(); void WeatherStep(int now, DWORD dice); void WeatherDraw(); void WeatherPump(); void RainDraw(DWORD to); void Chute(const float* from, const float* to, float hx, float hy, int what, int dive); /* what: 0 squad, 1 vehicle, 2 crate */ bool CargoFlies(DWORD id); void TowPace(DWORD id, float part); /* drives with this part of its speed, 0: as before */ bool InChute(DWORD id); /* hangs under a parachute */ bool CanDrop(DWORD kind); /* a unit of the mod that may jump out of a plane */ bool Wooded(float x, float y); /* a wood that still stands */ DWORD FindObject(const char* path); // an object of the game's data by its name, 0 if there is none
bool Falling(DWORD& before, DWORD n); // one less than last time: a row of objects goes one by one, and the log need not hear each of them
int DeckCoalition(DWORD deck); int DeckAlliance(DWORD deck); int AllianceMember(int alliance, WORD country); const char* CountryOf(WORD country); int UnitName(DWORD unit, char* to, int most); int LongText(ULONGLONG key, char* to, int most); // see specs.cpp
bool FlagPanel(DWORD box, bool& draw);
struct GoneMap { const BYTE* field; const WORD* when; int now, side, changes; float x0, y0, cell; float box[4]; bool any; }; GoneMap WhatIsGone(); bool TownAt(const float* at); int TownId(float x, float y); int TownState(float x, float y); struct Solid { DWORD id; float from[3], to[3], nose[3]; int kind; }; /* kind: 0 on the ground, 1 helicopter, 2 plane, 3 big plane */ int SolidsAt(Solid* to, int most, float& part); bool LightsOn(); void CardStart(); DWORD LandThread(); void AfarStart(); void AfarStep(); bool PathNamed(DWORD node, const char* what); bool FarGone(float x, float y); int FarGround(float x, float y); /* the far view, see afar.cpp */ void Mark(int what); void PlaneFlown(DWORD unit, int now); void WalkOut(DWORD company, int block, int now); int Inside(DWORD company, int which, DWORD* unit); void DestructTruth(bool on); void DestructAgain(); void DestructRuins(int from); void SightGone(float x, float y, float half, bool wall); // see destruct.h
int FirePoints(); // time of day, clouds, rain; see weather.cpp
int Battle(); // a number that changes with every new battle, for the simulation step only; see main.cpp
bool CargoStart();
int CargoKinds(DWORD id, BYTE* to, BYTE* size, BYTE* full, int most); int CargoSlots(DWORD id); bool IsDrone(DWORD id); int MissileTrait(DWORD kind); int RouteKind(DWORD kind); struct TraitLine { DWORD color; char label[24], text[64]; }; struct TraitSign { int sign, lines; DWORD color; char title[28]; TraitLine line[12]; }; int UnitTraits(DWORD unit, TraitSign* s, int most); /* the row of signs on the unit card, see card.cpp and signs.h */ int FobPlanes(DWORD* planes, DWORD* bases);  DWORD CargoWay(DWORD unit, float* end, float (*way)[2], int most); void CargoOrder(const DWORD* units, DWORD count, const float* place); bool GroupPanel(DWORD box, bool& draw); void GroupClick(POINT p); bool TabKey(bool back); /* one selected unit after the other, see view.h */ int DeployLines(float (*to)[4], int most); void CargoStep(int now); struct OwnUnit { DWORD id; float p[3]; DWORD name[2]; int ranges; float range[6]; BYTE air[6]; DWORD shell[6][2]; }; /* name: the unit and its company in the interface; range: of its weapons, the longest first, air: only against 1 helicopters, 2 planes; shell: the ammunition of up to two weapons with this range */ int ShellName(DWORD shell, char* to, int most); /* the weapon's name as the armory shows it, in capitals; returns its length */ int OwnUnits(OwnUnit* to, int most); int PickedUnits(OwnUnit* to, int most); /* the selected ones */ enum { KEY_NEXT, KEY_SIGHT, KEY_CAREFUL, KEY_PACE, KEYS }; int KeyOf(int tool); /* the key of a tool as Windows numbers it, 0 none; the player sets it in the game's own list of keys */ bool KeyTaken(DWORD key); bool HastyOn(); void HastyKey(); void PaceKey(); /* the player's units on the map, for the line of sight */ // what a plane carries, for the inventory at its name; -1: no such plane
struct Spent { int what; long long from; Spent(int w); ~Spent(); }; void Frame(const char* where); void Beat(int who); void Watched(CRITICAL_SECTION* lock, const char* name); // 0: a simulation step, 1: a picture. See main.cpp, Watch
struct AuraRow { DWORD radius, circle, arrows, icon; }; // one TCommandAuraSettings of the mod
void CommandSettings(const AuraRow* row, const DWORD* unit, int units); // no row: the mod does not use command units
void RouteSettings(const DWORD* unit, const DWORD* points, int n); // launchers whose missiles fly planned routes
int RouteClick(DWORD policy, const float* at, DWORD queue, float* to); int RouteMouse(DWORD policy, DWORD ev, float* to); void RouteDrop(); void MissileFuel(int metres); // planning, see routes.h
bool CommandTypes();   // the extension knows our command unit types
bool CommandStart(); // after CargoStart: both watch the same drawing call
struct SpecRow { DWORD side, place, type[2], units[2], second[2]; }; // one TDeckSpecDescriptor of the mod
struct PairRow { DWORD side, first, second, type[2]; }; // one TDeckPairDescriptor: which two specs (their places) the deck type consists of
static const int SPECS_MOST = 16, PAIRS_MOST = 64;
void SpecSettings(const SpecRow* row, int rows, const PairRow* pair, int pairs); // a number below 0: that list stays. Without both lists the decks stay as they are
bool SpecTypes();
bool SpecsStart();
struct LoadoutRow { DWORD unit; int menu, at[3]; };   // one TArmoryLoadoutDescriptor of the mod
bool SchemaStart(const void* runtime);                // registers that class with the extension
int LoadoutEntries(DWORD& version);
bool LoadoutEntry(int index, LoadoutRow& row);
