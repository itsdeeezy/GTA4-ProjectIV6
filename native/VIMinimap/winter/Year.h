#pragma once
// Is there snow at this start? The switch in VIWinter.ini and, with Season = 1 (the living year), the season the last game was in (VIWinter\year.txt,
// written by the winter script). Season 2, 3 and 4 are spring, summer and autumn.
static int WinterAtStart(const char* ini,int otherwise){
 if(!GetPrivateProfileIntA("Winter","Enabled",otherwise,ini))return 0;
 const int season=GetPrivateProfileIntA("Winter","Season",0,ini);if(season<1)return 1;if(season>1)return 0;
 std::string p=ini;const size_t at=p.find_last_of('\\');p=p.substr(0,at==std::string::npos?0:at+1)+"year.txt";
 FILE* f=nullptr;int snow=1;if(!fopen_s(&f,p.c_str(),"r")&&f){if(fscanf_s(f,"snow=%d",&snow)!=1)snow=1;fclose(f);}return snow?1:0;
}
