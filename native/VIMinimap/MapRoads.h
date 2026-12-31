// Shared by the pause preview and radar fallback. The engine's GPS still takes priority.
// ADJ is undirected for topology (component sizes and junctions), while DriveEdges
// follows the lane counts, including when leaving or arriving partway along a link.
static std::vector<std::vector<std::pair<int,float>>> DriveEdges;
static std::vector<uint8_t> canDepart,canArrive;
static void BuildDriveEdges() {
    DriveEdges.assign(NX.size(), {});
    for (size_t i = 0; i < LKA.size(); ++i) {
        int a = LKA[i], b = LKB[i];
        float len = HypF(NX[b]-NX[a], NY[b]-NY[a]);
        if (LKF[i]) DriveEdges[a].push_back({b,len});
        if (LKR[i]) DriveEdges[b].push_back({a,len});
    }
    // A few one-way service links have no legal exit or entrance. Only use
    // these masks on a failed trip so local routes on a spur still work.
    std::vector<std::vector<int>> reverse(NX.size());
    int hub=-1;
    for (size_t u=0;u<NX.size();u++) {
        for (auto e:DriveEdges[u]) reverse[e.first].push_back((int)u);
        if (NCOMP[u]==g_mainComp && (hub<0 || ADJ[u].size()>ADJ[hub].size())) hub=(int)u;
    }
    canDepart.assign(NX.size(),0); canArrive.assign(NX.size(),0);
    if (hub<0) return;
    std::vector<int> q{hub}; canArrive[hub]=1;
    for (size_t i=0;i<q.size();i++) for (auto e:DriveEdges[q[i]])
        if (!canArrive[e.first]) {canArrive[e.first]=1; q.push_back(e.first);}
    q.assign(1,hub); canDepart[hub]=1;
    for (size_t i=0;i<q.size();i++) for (int v:reverse[q[i]])
        if (!canDepart[v]) {canDepart[v]=1; q.push_back(v);}
}

template<class Visit>
static bool VisitLinks(float x,float y,float r,Visit visit) {
    const int x0 = std::max(0,(int)floorf((x-r-LGX0)/40.f));
    const int y0 = std::max(0,(int)floorf((y-r-LGY0)/40.f));
    const int x1 = std::min(LGW-1,(int)floorf((x+r-LGX0)/40.f));
    const int y1 = std::min(LGH-1,(int)floorf((y+r-LGY0)/40.f));
    for (int j=y0;j<=y1;j++) for (int i=x0;i<=x1;i++)
        for (int link : LGRID[(size_t)j*LGW+i]) if (visit(link)) return true;
    return false;
}
static bool NearJunction(float x,float y,float r) {
    auto junction = [&](int i) {
        float dx=NX[i]-x, dy=NY[i]-y;
        return ADJ[i].size()>=3 && dx*dx+dy*dy<r*r;
    };
    return VisitLinks(x,y,r,[&](int i){return junction(LKA[i]) || junction(LKB[i]);});
}
struct RoadHit {
    int link=-1;
    float x=0,y=0,z=0,t=0,score=1e18f;
};
static RoadHit SnapRoad(float x,float y,float z,bool useHeight,float limit,int retry=0) {
    RoadHit hit;
    auto consider = [&](int i) {
        const int a=LKA[i], b=LKB[i];
        if (NCOMP[a]!=g_mainComp) return false;
        if (retry==1 && !((LKF[i] && canDepart[b]) || (LKR[i] && canDepart[a]))) return false;
        if (retry==2 && !((LKF[i] && canArrive[a]) || (LKR[i] && canArrive[b]))) return false;
        float dx=NX[b]-NX[a], dy=NY[b]-NY[a], len2=dx*dx+dy*dy;
        if (len2<.001f) return false;
        float t=std::clamp(((x-NX[a])*dx+(y-NY[a])*dy)/len2,0.f,1.f);
        float px=NX[a]+t*dx, py=NY[a]+t*dy, pz=NZ[a]+t*(NZ[b]-NZ[a]);
        float dh=useHeight ? std::min(15.f,fabsf(z-pz)) : 0.f;
        float score=(px-x)*(px-x)+(py-y)*(py-y)+dh*dh;
        if (score<hit.score || (score==hit.score && i<hit.link)) hit={i,px,py,pz,t,score};
        return false;
    };
    VisitLinks(x,y,32.f,consider);
    if (hit.score>32.f*32.f) VisitLinks(x,y,limit,consider);
    if (hit.score>limit*limit) hit.link=-1;
    return hit;
}
static inline float TerrZ(float x,float y);
static bool GpsNode(int i) {return NX.size()!=(size_t)GPS_NODES || ((GPS_MASK[i>>3]>>(i&7))&1);}
// (ORDER 32, player report 25 Dec) the road a marker on the map means. GTA IV looks for a blip's road with 3 x the height difference in the
// score, so the marker's height decides between the street and the raised road or bridge deck over it: a height taken from above
// (0x8E8590: 0.3 * (|dx| + |dy| + 3 |dz|)) led up the bridge. Nearest road the GPS can use; when that one runs over or under the ground
// and a road on the ground is within 25 m of the marker, that one. tried: heights already used (4 m), for a next try.
static RoadHit MarkerRoad(float x,float y,const float* tried=nullptr,int nTried=0,int* level=nullptr) {
    RoadHit any,ground; int anyLevel=0;
    if (LGRID.empty()) return any;
    for (float r : {48.f,160.f,500.f,1200.f}) {
        VisitLinks(x,y,r,[&](int i){
            const int a=LKA[i], b=LKB[i];
            if (NCOMP[a]!=g_mainComp || !GpsNode(a) || !GpsNode(b)) return false;
            const float dx=NX[b]-NX[a], dy=NY[b]-NY[a], len2=dx*dx+dy*dy; if (len2<.25f) return false;
            const float t=std::clamp(((x-NX[a])*dx+(y-NY[a])*dy)/len2,0.f,1.f);
            const float px=NX[a]+t*dx, py=NY[a]+t*dy, pz=NZ[a]+t*(NZ[b]-NZ[a]);
            for (int k=0;k<nTried;k++) if (fabsf(pz-tried[k])<4.f) return false;
            const float score=(px-x)*(px-x)+(py-y)*(py-y), over=pz-TerrZ(px,py);
            const int lv=over>4.f ? 1 : over<-4.f ? 2 : 0;
            if (score<any.score) {any={i,px,py,pz,t,score}; anyLevel=lv;}
            if (!lv && score<ground.score) ground={i,px,py,pz,t,score};
            return false;
        });
        if (any.link>=0 && any.score<=r*r) break;
    }
    if (anyLevel && ground.link>=0 && ground.score<25.f*25.f) {any=ground; anyLevel=0;}
    if (level) *level=anyLevel;
    return any;
}
// out: height, the road's point x y, metres to it, level (0 on the ground, 1 raised, 2 below). 1 = a road, 0 = none near (the ground's height), -1 = no data
extern "C" __declspec(dllexport) int __cdecl MM_MarkerZ(float x,float y,const float* tried,int nTried,float* out) {
    if (!out) return -1;
    out[0]=0; out[1]=x; out[2]=y; out[3]=0; out[4]=0;
    if (!g_dataOk || LGRID.empty() || !(fabsf(x)<20000.f && fabsf(y)<20000.f)) return -1;
    int level=0; const RoadHit h=MarkerRoad(x,y,tried,tried ? std::clamp(nTried,0,8) : 0,&level);
    if (h.link<0) {out[0]=TerrZ(x,y); return 0;}
    out[0]=h.z; out[1]=h.x; out[2]=h.y; out[3]=sqrtf(h.score); out[4]=(float)level; return 1;
}
static void SearchRoads(RoadHit s,RoadHit t,std::vector<float>& out) {
    if (s.link<0 || t.link<0) return;
    auto append=[&](float x,float y) {
        if (out.empty() || HypF(x-out[out.size()-2],y-out.back())>.01f) {
            out.push_back(x); out.push_back(y);
        }
    };
    if (s.link==t.link && (s.t<=t.t ? LKF[s.link] : LKR[s.link])) {
        append(s.x,s.y); append(t.x,t.y); return;
    }
    int sa=LKA[s.link], sb=LKB[s.link], ta=LKA[t.link], tb=LKB[t.link];
    auto dist=[](int i,const RoadHit& h) {return HypF(NX[i]-h.x,NY[i]-h.y);};
    using Q=std::pair<float,int>;
    std::priority_queue<Q,std::vector<Q>,std::greater<Q>> queue;
    std::vector<float> cost(NX.size(),1e30f);
    std::vector<int> prev(NX.size(),-1);
    auto relax=[&](int v,float g,int from) {
        if (g>=cost[v]) return;
        prev[v]=from; cost[v]=g; queue.push({g+dist(v,t),v});
    };
    if (LKR[s.link] || s.t<=.001f) relax(sa,dist(sa,s),-1);
    if (LKF[s.link] || s.t>=.999f) relax(sb,dist(sb,s),-1);
    int end=-1;
    while (!queue.empty()) {
        auto [f,u]=queue.top(); queue.pop();
        if (f>cost[u]+dist(u,t)+.001f) continue;
        if ((u==ta && (LKF[t.link] || t.t<=.001f)) ||
            (u==tb && (LKR[t.link] || t.t>=.999f))) {end=u;break;}
        for (auto e:DriveEdges[u]) relax(e.first,cost[u]+e.second,u);
    }
    if (end<0) return;
    std::vector<int> path;
    for (int v=end;v>=0;v=prev[v]) path.push_back(v);
    // Keep the pin at the requested position. Connecting the pavement to a pin
    // inside a block or across water would show a nonexistent road.
    append(s.x,s.y);
    for (auto i=path.rbegin();i!=path.rend();++i) append(NX[*i],NY[*i]);
    append(t.x,t.y);
}
static void ComputeRoute(float fx,float fy,float tx,float ty,float z,std::vector<float>& out) {
    out.clear();
    auto s=SnapRoad(fx,fy,z,true,160.f), t=MarkerRoad(tx,ty);      // (ORDER 32) the same road the game's GPS is given
    if (t.link<0 || t.score>160.f*160.f) t=SnapRoad(tx,ty,0,false,160.f);
    if (s.link<0 || t.link<0) return;
    SearchRoads(s,t,out);
    if (!out.empty()) return;
    auto a=SnapRoad(fx,fy,z,true,90.f,1), b=SnapRoad(tx,ty,0,false,90.f,2);
    if (a.link!=s.link || b.link!=t.link) SearchRoads(a,b,out);
}
