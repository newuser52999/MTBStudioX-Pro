// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#include "mtb_fighting_engine.hpp"
#include <cstdlib>
#include <iostream>
#include <memory>
#include <vector>
using namespace mtb::fighting::advanced;
static int passed=0,failed=0;
static void ck(bool b,const char*s){if(b)++passed;else{++failed;std::cerr<<"FAIL "<<s<<'\n';}}
static bool rejectSecond(void*ptr,Id id,Vec3 proposed,Vec3*out)noexcept{*out=proposed;auto*n=static_cast<int*>(ptr);++*n;return id.slot!=1;}
static Move strong(){Move m;m.button=BtnLight;m.startup=1;m.active=2;m.recovery=3;m.damage=10000;m.hitStun=6;m.range=1500;return m;}
int main(){
 auto w=std::make_unique<World>();Id a,b;ck(w->create(1,Mode::TwoD,a)==Result::Ok,"create a");ck(w->create(2,Mode::TwoD,b)==Result::Ok,"create b");Fighter f{};ck(w->get(a,f),"read fighter");f.health=1;Fighter unchanged{};ck(w->get(a,unchanged)&&unchanged.health==10000,"read-only copy");ck(!w->get({99,1},f),"invalid id");ck(w->define_move(a,strong())==Result::Ok,"move a");ck(w->define_move(b,strong())==Result::Ok,"move b");ck(w->submit(a,1,{0,0,BtnLight})==Result::Ok,"input a");ck(w->submit(b,1,{0,0,BtnLight})==Result::Ok,"input b");ck(w->tick()==Result::Ok,"start both");w->clear_events();ck(w->tick()==Result::Ok,"resolve both");Fighter fa{},fb{};w->get(a,fa);w->get(b,fb);ck(fa.health==0&&fb.health==0,"simultaneous knockout trade");ck(w->stats().knockouts==2,"two knockouts counted");w->clear_events();
 auto rear=std::make_unique<World>();Id c,d;rear->create(2,Mode::TwoD,c);rear->create(1,Mode::TwoD,d);rear->define_move(c,strong());rear->define_move(d,strong());rear->submit(c,1,{0,0,BtnLight});rear->submit(d,1,{0,0,BtnLight});rear->tick();rear->clear_events();rear->tick();rear->get(c,fa);rear->get(d,fb);ck(fa.health==0&&fb.health==0&&rear->stats().knockouts==2,"trade slot order independence");
 auto tx=std::make_unique<World>();Id p,q;tx->create(1,Mode::ThreeD,p);tx->create(2,Mode::ThreeD,q);tx->submit(p,1,{1,1,0});tx->submit(q,1,{1,1,0});auto before=tx->checksum();int calls=0;tx->set_collision_provider({&calls,rejectSecond});ck(tx->tick()==Result::Rejected,"collision callback failure");ck(calls==2,"callback reached second fighter");ck(tx->frame()==0&&tx->checksum()==before,"transaction rollback exact");tx->set_collision_provider({});ck(tx->tick()==Result::Ok,"recover after failure");tx->get(p,fa);tx->get(q,fb);ck(fa.position.x==60&&fb.position.x==60,"movement post commit");
 std::vector<std::uint8_t> bytes;ck(tx->save(bytes)==Result::Ok,"save");auto loaded=std::make_unique<World>();ck(loaded->load(bytes)==Result::Ok,"snapshot load");ck(loaded->checksum()==tx->checksum(),"snapshot exact");auto keep=loaded->checksum();bytes[17]^=0x5C;ck(loaded->load(bytes)==Result::Corrupt,"checksum failure");ck(loaded->checksum()==keep,"load atomicity");bytes.resize(7);ck(loaded->load(bytes)==Result::Corrupt,"truncation rejection");
 std::vector<std::uint8_t> clean;tx->save(clean);ck(loaded->load(clean)==Result::Ok,"restore clean");
 // Malformed generation with recomputed checksum must fail semantic validation.
 auto tampered=clean;constexpr std::size_t firstGenerator=6+8+32+22;
 if(tampered.size()>firstGenerator+11){for(std::size_t k=0;k<4;++k)tampered[firstGenerator+k]=0;
 std::uint64_t h=14695981039346656037ull;for(std::size_t k=0;k<tampered.size()-8;++k){h^=tampered[k];h*=1099511628211ull;}
 for(unsigned k=0;k<8;++k)tampered[tampered.size()-8+k]=static_cast<std::uint8_t>(h>>(8*k));
 ck(loaded->load(tampered)==Result::Corrupt,"semantic reject even valid checksum");ck(loaded->checksum()==keep,"semantic reject atomicity");}
bool same=true;for(int i=0;i<300;++i){tx->clear_events();loaded->clear_events();if(tx->tick()!=Result::Ok||loaded->tick()!=Result::Ok||tx->checksum()!=loaded->checksum())same=false;}ck(same,"deterministic replay 300 ticks");
 auto solo=std::make_unique<World>();Id r,s;solo->create(1,Mode::TwoD,r);solo->create(1,Mode::TwoD,s);ck(solo->damage(r,s,100)==Result::Rejected,"friendly fire disabled");ck(solo->transition(s,State::StandingBlock)==Result::Ok,"block state");ck(solo->set_health(s,10001)==Result::Invalid,"health bound");ck(solo->set_position(s,{40000,0,0})==Result::Invalid,"stage bound");ck(solo->set_position(s,{0,0,0})==Result::Ok,"stage move");Id stale=s;ck(solo->remove(stale)==Result::Ok,"remove");ck(!solo->get(stale,f),"old generation invalid");Id newId;ck(solo->create(1,Mode::TwoD,newId)==Result::Ok&&newId!=stale,"slot generation change");
 auto cap=std::make_unique<World>();Id out;bool all=true;for(int i=0;i<64;++i)all&=cap->create(static_cast<std::uint8_t>(i),Mode::TwoD,out)==Result::Ok;ck(all&&cap->create(1,Mode::TwoD,out)==Result::Capacity,"fighter capacity");
 ck(World::overlap({{0,0,0},{10,10,10}},{{10,0,0},{10,10,10}}),"AABB");ck(World::swept({{0,0,0},{10,10,10}},{100,0,0},{{80,0,0},{10,10,10}}),"swept broadphase");Move m=strong();ck(convert60(m)==Result::Ok&&m.startup==2&&m.active==4,"frame conversion");InputBuffer sample;sample.push(1,{-1,0,0});sample.push(2,{0,0,0});sample.push(3,{1,0,0});const std::int8_t seq[]={-1,0,1};ck(sample.sequence(seq,3,3),"direction match");ck(!sample.sequence(seq,30,3),"expire");
 std::cout<<"CHECKS "<<passed+failed<<" PASS "<<passed<<" FAIL "<<failed<<'\n';return failed?EXIT_FAILURE:EXIT_SUCCESS;
}
