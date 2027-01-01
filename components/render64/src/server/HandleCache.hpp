#pragma once
#include <cstdint>
#include <unordered_map>
namespace iv6bench {
// Used only on the serialized D3D9 device command thread. Entries point at
// mapped values (stable across rehash). Reassigning an existing handle is
// visible immediately. Lifetime changes go through these erase overloads.
template<typename T, size_t N>
class Handles final : public std::unordered_map<uint32_t,T> {
 using Base=std::unordered_map<uint32_t,T>;
 static_assert(N && !(N&(N-1)));
 struct Entry { T* value=nullptr; uint32_t id=0; };
 Entry cache[N]{};
 static size_t slot(uint32_t id) noexcept {return (id^(id>>13))&(N-1);}
 void forget(uint32_t id){auto& e=cache[slot(id)];if(e.id==id)e.value=nullptr;}
public:
 Handles()=default;
 Handles(const Handles&)=delete;
 Handles& operator=(const Handles&)=delete;
 T lookup(uint32_t id){
   auto& e=cache[slot(id)];
   if(e.value&&e.id==id)return *e.value;
   auto& v=Base::operator[](id);
   e={&v,id}; return v;
 }
 size_t erase(uint32_t id){forget(id);return Base::erase(id);}
 typename Base::iterator erase(typename Base::const_iterator it){forget(it->first);return Base::erase(it);}
 void clear() noexcept {for(auto& e:cache)e.value=nullptr;Base::clear();}
};
}