#pragma once
#include <windows.h>
#include <array>
#include <initializer_list>
#include <stdexcept>
#include <utility>

namespace lr {
enum class HotkeyAction { Replay, ClassicHud, QuickShot, RegionShot, PerformanceHud, Direct, Marker, Count };

struct GlobalKey {
    UINT key=0,modifiers=0;
    bool valid()const{return key&&modifiers;}
    bool operator==(GlobalKey other)const{return key==other.key&&modifiers==other.modifiers;}
};

class GlobalHotkeys {
    struct Binding { GlobalKey key; int id=0; };
    static constexpr size_t count=size_t(HotkeyAction::Count);
    static constexpr int firstId=0x5100;
    std::array<Binding,count> active_{};
public:
    // Keep all live registrations until every new combination is registered and saved.
    // A swap reuses the existing OS registrations and only changes their dispatch.
    template<class Save>
    void replace(HWND owner,std::initializer_list<std::pair<HotkeyAction,GlobalKey>> changes,Save save){
        auto next=active_;
        for(auto [action,key]:changes)next[size_t(action)]={key,0};
        for(size_t i=0;i<count;++i)for(size_t j=0;j<i;++j)
            if(next[i].key.valid()&&next[i].key==next[j].key)
                throw std::runtime_error("快捷键与 LiteReplay 的其他操作冲突 / Shortcut is assigned to another LiteReplay action");

        std::array<bool,2*count> used{},staged{};
        for(auto binding:active_)if(binding.id)used[binding.id-firstId]=true;
        try{
            for(auto& binding:next){
                if(binding.id||!binding.key.valid())continue;
                for(auto old:active_)if(old.id&&old.key==binding.key){binding.id=old.id;break;}
                if(binding.id)continue;
                size_t slot=0;
                while(used[slot])++slot;
                if(!RegisterHotKey(owner,firstId+int(slot),binding.key.modifiers|MOD_NOREPEAT,binding.key.key))
                    throw std::runtime_error("Windows 无法注册快捷键，可能已被占用 / Windows could not register the shortcut");
                used[slot]=staged[slot]=true;
                binding.id=firstId+int(slot);
            }
            save();
        }catch(...){
            for(size_t i=0;i<staged.size();++i)if(staged[i])UnregisterHotKey(owner,firstId+int(i));
            throw;
        }
        for(auto old:active_)if(old.id){
            bool retained=false;
            for(auto binding:next)if(binding.id==old.id)retained=true;
            if(!retained)UnregisterHotKey(owner,old.id);
        }
        active_=next;
    }
    HotkeyAction action(WPARAM id,LPARAM key)const{
        for(size_t i=0;i<count;++i)if(active_[i].id&&WPARAM(active_[i].id)==id&&
            active_[i].key==GlobalKey{HIWORD(key),UINT(LOWORD(key)&(MOD_ALT|MOD_CONTROL|MOD_SHIFT))})
            return HotkeyAction(i);
        return HotkeyAction::Count;
    }
    void clear(HWND owner){
        for(auto& binding:active_)if(binding.id){UnregisterHotKey(owner,binding.id);binding={};}
    }
};
}
