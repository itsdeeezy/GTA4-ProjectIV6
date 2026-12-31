// What the script tells the snow field (feet, wheels, blood, heat, ploughs): copied and put into a queue, a helper gives it to the field one after the other.
// The script's own call no longer waits for the field's lock, which a helper that builds a ground piece can hold for a millisecond or two (Snow1590: 1.3 to 2.9 ms).
// Nothing is left out and the order stays: a footprint is told once. Test word mail=0: the script waits for the field, as before.
namespace Mail{
struct Letter{std::vector<char> v;int n=0;};
static std::mutex door;static std::vector<Letter> queue_,spare;static HANDLE bell=nullptr;static bool broken=false;static std::atomic<int> inHand{0};
static double spent=0,most=0;static int calls=0,longest=0,direct=0;
struct Clock{double t=nowMs();~Clock(){const double w=nowMs()-t;spent+=w;most=std::max(most,w);calls++;}};
static bool give(Letter& l){__try{Snow::apply(*reinterpret_cast<const Packet*>(l.v.data()),l.n);return true;}__except(EXCEPTION_EXECUTE_HANDLER){return false;}}
static DWORD WINAPI work(void*){
 std::vector<Letter> now;for(;;){WaitForSingleObject(bell,INFINITE);
  for(;;){now.clear();{std::lock_guard<std::mutex> l(door);now.swap(queue_);inHand=int(now.size());}if(now.empty())break;
   for(auto& q:now){bool ok=false;try{ok=give(q);}catch(...){}if(!ok&&!broken){broken=true;Log("snow field: fault beside the game, from now on the script waits for it");}inHand--;}
   std::lock_guard<std::mutex> l(door);for(auto& q:now)if(spare.size()<16)spare.push_back(std::move(q));}}
 return 0;
}
// true = it is on its way. Whoever finds a long queue gives his letter himself, after the others have gone: then the field is behind and more letters would not help.
static bool post(const float* data,size_t bytes,int n){
 if(!bell){if(T_mail<.5f)return false;bell=CreateEventA(nullptr,FALSE,FALSE,nullptr);HANDLE h=bell?CreateThread(nullptr,262144,work,nullptr,STACK_SIZE_PARAM_IS_A_RESERVATION,nullptr):nullptr;if(!h){broken=true;return false;}CloseHandle(h);}
 size_t many;{std::lock_guard<std::mutex> l(door);many=queue_.size()+inHand;}
 if(broken||T_mail<.5f||many>40){for(int i=0;i<200;i++){{std::lock_guard<std::mutex> l(door);if(queue_.empty()&&inHand<=0)break;}Sleep(1);}direct++;return false;}
 Letter q;{std::lock_guard<std::mutex> l(door);if(!spare.empty()){q=std::move(spare.back());spare.pop_back();}}
 q.v.assign((const char*)data,(const char*)data+bytes);q.n=n;
 {std::lock_guard<std::mutex> l(door);queue_.push_back(std::move(q));longest=std::max(longest,int(queue_.size())+inHand);}SetEvent(bell);return true;
}
static void report(){if(calls)Log("hand-over of the script: %.3f ms each, at most %.2f, %d calls; %d letters waiting at most, %d given by the script itself",spent/calls,most,calls,longest,direct);spent=most=0;calls=longest=direct=0;}
}
