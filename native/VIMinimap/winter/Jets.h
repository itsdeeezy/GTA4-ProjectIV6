// Fountains stand still while the water is frozen. The game starts and keeps up each of its effects by looking up a tag in one table, filled from
// common\data\effects\entityFx.dat at every load; an effect whose tag is not there is left out, a running one fades. So the tags of the fountains are
// turned over in memory while winter water is on, and turned back when it goes. No file and no code of the game is touched.
// GTAIV.exe 1.2.0.59: table at 0x171DEE8, count at +4, records of 0x5C bytes from +8 (tag, effect, limits); read by 0xD23C10, found by 0xD21630.
// Every record is recognised by both of its names, so another version of the game is left alone. Off: VIWinter.ini FrozenWater=0.
namespace Jets {
struct Pair{DWORD tag,effect;};
static const Pair all[]={{0xF5CD5209,0x2B19E84F},{0x3A480F33,0x4B6CCDD2},{0xF90D609F,0x2B19E84F},{0x104CD5D2,0x7EA351C0},{0x35473F99,0x2B19E84F},{0xCAD106A2,0x2B19E84F},   // 5th Avenue, city hall, any, Rockefeller, upper and lower tier
 {0xB9872E35,0x7DDF156A},{0xC8CE8480,0xAF16A9EE},{0xEB535721,0x00EA3B38},{0x146A7377,0x352AF60A},{0xCD5D91AD,0xDC44E049},{0x9357FED2,0xFBC0C651}};                           // castle up and low, spout, corners, pour, central
static int turn(BYTE* table,bool still,int& known){       // how many tags were changed
 int changed=0;known=0;const int n=*(volatile int*)(table+4);if(n<1||n>60)return 0;
 for(int i=0;i<n;i++){DWORD* q=(DWORD*)(table+8+i*0x5C);for(auto& p:all)if(q[1]==p.effect&&(q[0]==p.tag||q[0]==~p.tag)){known++;const DWORD w=still?~p.tag:p.tag;if(q[0]!=w){InterlockedExchange((volatile LONG*)q,LONG(w));changed++;}break;}}
 return changed;
}
static void tick(bool still){                             // render thread; looks once a second, the game fills the table anew at each load
 static ULONGLONG next=0;const ULONGLONG now=GetTickCount64();if(now<next)return;next=now+1000;
 int known=0,changed=0;__try{changed=turn((BYTE*)VA(0x171DEE8),still,known);}__except(EXCEPTION_EXECUTE_HANDLER){next=~0ull;Log("fountains: no table");return;}
 if(changed)Log("fountains: %d of %d jets %s",changed,known,still?"off":"on again");
}
}
