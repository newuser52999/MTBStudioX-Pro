#include "../Source/Core/fps_equipment_inventory.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>

using namespace mtb::fps;
static void require(bool ok,const char* message) {
    if (!ok) { std::cerr<<message<<'\n'; std::exit(1); }
}
static bool same(const EquipmentItem& a,const EquipmentItem& b) {
    return a.item_id==b.item_id && a.resource==b.resource &&
           a.loaded_capacity==b.loaded_capacity && a.reserve_capacity==b.reserve_capacity &&
           a.loaded==b.loaded && a.reserve==b.reserve;
}
int main() {
    EquipmentInventory inv;
    require(inv.count()==0 && !inv.selected_slot() && !inv.item(8),"empty inventory");
    require(inv.use_selected()==ItemUseResult::NoSelection && inv.replenish_selected()==0,
            "empty operations");
    const EquipmentItem tool{1,ItemResource::Unlimited,0,0,0,0};
    const EquipmentItem charge_item{2,ItemResource::Limited,5,12,3,7};
    require(inv.equip(4,tool)&&inv.selected_slot()==4 && inv.count()==1,"initial item");
    require(inv.equip(2,charge_item)&&inv.selected_slot()==4 && inv.count()==2,"second item");
    require(!inv.equip(1,charge_item)&&!inv.equip(4,charge_item)&&!inv.equip(8,tool),
            "duplicates and occupied slots rejected");
    require(!inv.select(1)&&inv.selected_slot()==4,"selection failure atomic");
    require(inv.use_selected()==ItemUseResult::Used&&inv.replenish_selected()==0&&
            inv.add_reserve(4,10)==0&&same(*inv.item(4),tool),"unlimited resource");
    require(inv.select(2),"select limited item");
    require(inv.use_selected(2)==ItemUseResult::Used&&inv.item(2)->loaded==1,"consume");
    auto before=*inv.item(2);
    require(inv.use_selected(9)==ItemUseResult::InsufficientResource&&
            inv.use_selected(0)==ItemUseResult::InvalidAmount&&same(*inv.item(2),before),
            "insufficient/invalid atomic");
    require(inv.replenish_selected()==4 && inv.item(2)->loaded==5 && inv.item(2)->reserve==3,
            "transfer conserved");
    require(inv.replenish_selected()==0,"full");
    require(inv.add_reserve(2,std::numeric_limits<std::uint32_t>::max())==9&&
            inv.item(2)->reserve==12,"bounded pickup");
    require(inv.add_reserve(2,1)==0&&inv.add_reserve(8,1)==0,"no overflow");
    require(inv.remove(2)&&inv.selected_slot()==4&&inv.count()==1,"selected removal fallback");
    require(inv.remove(4)&&!inv.selected_slot()&&inv.count()==0,"last item removed");
    require(!inv.remove(4)&&!inv.remove(8),"invalid remove");

    EquipmentItem bad=charge_item;bad.item_id=0;
    require(!inv.equip(0,bad),"zero id");
    bad=charge_item;bad.loaded=6;
    require(!inv.equip(0,bad),"loaded overflow");
    bad=charge_item;bad.reserve=13;
    require(!inv.equip(0,bad),"reserve overflow");
    bad=charge_item;bad.resource=static_cast<ItemResource>(255);
    require(!inv.equip(0,bad),"unknown resource type");
    bad=tool;bad.reserve=1;
    require(!inv.equip(0,bad),"unlimited cannot carry reserve");
    bad=charge_item;bad.loaded_capacity=1000001;
    require(!inv.equip(0,bad)&&inv.count()==0&&!inv.selected_slot(),"capacity bound");

    for(std::size_t i=0;i<EquipmentInventory::maximum_slots;++i) {
        auto unique=tool;
        unique.item_id=static_cast<std::uint64_t>(i)+10;
        require(inv.equip(i,unique),"fill slots");
    }
    require(inv.count()==8 && inv.select(7)&&inv.remove(7)&&inv.selected_slot()==0,
            "deterministic first occupied fallback");
    inv.clear();
    require(inv.count()==0&&!inv.selected_slot(),"clear all");

    // Check transfer conservation and use behavior across all small capacities.
    for(std::uint32_t capacity=1;capacity<=10;++capacity)
        for(std::uint32_t loaded=0;loaded<=capacity;++loaded)
            for(std::uint32_t reserve=0;reserve<=10;++reserve)
                for(std::uint32_t use=1;use<=11;++use) {
                    inv.clear();
                    const EquipmentItem entry{42,ItemResource::Limited,capacity,10,loaded,reserve};
                    require(inv.equip(0,entry),"sweep equip");
                    const auto result=inv.use_selected(use);
                    const auto after_use=*inv.item(0);
                    const auto consumed=use<=loaded?use:0U;
                    require(result==(use<=loaded?ItemUseResult::Used:ItemUseResult::InsufficientResource)&&
                            after_use.loaded==loaded-consumed,"sweep consumption");
                    const auto transferred=inv.replenish_selected();
                    const auto final=*inv.item(0);
                    require(transferred==(std::min)(reserve,capacity-(loaded-consumed))&&
                            final.loaded+final.reserve==loaded+reserve-consumed&&
                            final.valid(),"sweep conservation");
                }
    return 0;
}
