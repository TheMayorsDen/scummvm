#ifndef COMMON_VMACH_H
#define COMMON_VMACH_H

#include "common/array.h"
#include "common/str.h"

namespace Common {

class VarReader {
public:
virtual ~VarReader() {}
virtual int readVar(int id) = 0;
virtual int readOwner(int obj) { return 0; }
};

class VMAchievements {
public:
~VMAchievements();
struct Cond { int var; int op; int value; bool owner; };
struct Event { int kind; int verb, a, b, ego, room; Array<int> anyA, anyB; Array< Array<int> > groupsA, groupsB; bool countAll; Array<int> onlyRooms; Array<int> forbidRooms; int firstRoom; bool either; int distinct; int count; };
struct Ach  { String id, title, desc; int points; Array<Cond> all; bool unlocked; bool isEvent; Event ev; };

bool load(const String &gameId);
static void logLine(const String &s);
static void tick();
static void setBusy(bool busy);
static String cleanName(const unsigned char *name);
String poll(VarReader *r);
String onSentence(int verb, int a, int b, int ego, int room);
String onPickup(int obj);
String onRoom(int room);
void dumpChanges(VarReader *r, int maxVar);

private:
Array<Ach> _list;
Array<int> _last;
bool check(const Ach &a, VarReader *r);
String unlock(Ach &a);
};

} // namespace Common

#endif
