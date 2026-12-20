// Copyright (c) 2026 MTBSTUDIOX - MTBSTUDIOX PRO. All rights reserved.
#include "mtb_fighting_engine.hpp"
#include <array>
#include <iostream>
#include <memory>
#include <vector>
using namespace mtb::fighting::advanced;
namespace {
int failures=0;
void check(bool condition,const char* msg){if(!condition){++failures;std::cerr<<"FAIL "<<msg<<'\n';}}
void put(std::vector<std::uint8_t>&bytes,std::size_t offset,std::uint64_t n,unsigned width){
 for(unsigned i=0;i<width;++i)bytes.at(offset+i)=static_cast<std::uint8_t>(n>>(8*i));
}
void sign(std::vector<std::uint8_t>&bytes){
 std::uint64_t h=14695981039346656037ULL;
 for(std::size_t i=0;i<bytes.size()-8;++i){h^=bytes[i];h*=1099511628211ULL;}
 put(bytes,bytes.size()-8,h,8);
}
}
int main(){
 InputBuffer history{};
 for(Frame tick=1;tick<=140;++tick){
  const auto direction=static_cast<std::int8_t>(tick==136?-1:tick==137?0:1);
  check(history.push(tick,{direction,0,0})==Result::Ok,"history push");
 }
 const std::array<std::int8_t,3> sequence{-1,0,1};
 check(history.sequence(sequence,138,2),"future samples do not hide valid sequence after ring wrap");
 check(!history.sequence(sequence,137,2),"future sample cannot complete sequence");
 check(!history.sequence(sequence,138,1),"sequence starts outside tolerance");
 auto world=std::make_unique<World>(),loaded=std::make_unique<World>(),scratch=std::make_unique<World>();
 Id id;
 if(world->create(1,Mode::TwoD,id)!=Result::Ok||
    world->submit(id,0,{-1,0,0})!=Result::Ok||
    world->submit(id,1,{0,0,0})!=Result::Ok||
    world->submit(id,2,{1,0,0})!=Result::Ok)return 2;
 std::vector<std::uint8_t> clean;
 if(world->save(clean)!=Result::Ok||loaded->load(clean)!=Result::Ok)return 3;
 check(world->checksum()==loaded->checksum(),"valid tick zero snapshot");
 // MBT2: fixed header and first live slot with zero moves.
 constexpr std::size_t frameOffset=6,ticksOffset=14;
 constexpr std::size_t inputCount=6+8+32+22+100,head=inputCount+4,ring=head+4,sampleBytes=12;
 auto bad=clean;
 put(bad,ring+sampleBytes,0,8);sign(bad);
 const auto expected=loaded->checksum();
 check(loaded->load(bad)==Result::Corrupt,"duplicate input tick rejected despite valid hash");
 check(loaded->checksum()==expected,"duplicate rejection atomic");
 if(loaded->load(clean)!=Result::Ok)return 3;
 // Move the partial ring head to a noncanonical position; occupied tick order
 // is still increasing because the unused slot contains default tick zero.
 bad=clean;put(bad,head,4,4);put(bad,ring+3*sampleBytes,3,8);sign(bad);
 check(loaded->load(bad)==Result::Corrupt,"noncanonical partial ring head rejected");
 check(loaded->checksum()==expected,"head rejection atomic");
 if(loaded->load(clean)!=Result::Ok)return 3;
 bad=clean;put(bad,ring+2*sampleBytes,MaxHistory+1,8);sign(bad);
 check(loaded->load(bad)==Result::Corrupt,"input beyond future window rejected");
 check(loaded->checksum()==expected,"future rejection atomic");
 // Move a legitimate saved history close to the uint64 frame limit.
 auto limit=clean;put(limit,ring+2*sampleBytes,UINT64_MAX-2,8);put(limit,frameOffset,UINT64_MAX-1,8);put(limit,ticksOffset,UINT64_MAX-1,8);sign(limit);
 if(loaded->load(limit)!=Result::Ok){check(false,"near-limit valid snapshot loads");return 1;}
 check(loaded->submit(id,UINT64_MAX-2,{})==Result::Invalid,"past input rejected near limit");
 check(loaded->submit(id,UINT64_MAX,{})==Result::Ok,"last representable input accepted");
 check(loaded->tick_with_workspace(*scratch)==Result::Ok,"last representable tick");
 auto last=loaded->checksum();
 check(loaded->tick_with_workspace(*scratch)==Result::Overflow,"frame overflow rejected");
 check(loaded->checksum()==last,"overflow atomic");
 std::vector<std::uint8_t>finalBytes;
 check(loaded->save(finalBytes)==Result::Ok&&world->load(finalBytes)==Result::Ok&&world->checksum()==last,"final frame snapshot round trip");
 // A fully wrapped live ring is legal: count saturates but head continues.
 auto wrapped=std::make_unique<World>();
 if(wrapped->create(1,Mode::TwoD,id)!=Result::Ok)return 4;
 for(Frame tick=1;tick<=140;++tick){
  if(wrapped->submit(id,tick,{1,0,0})!=Result::Ok||wrapped->tick_with_workspace(*scratch)!=Result::Ok)return 4;
 }
 check(wrapped->save(finalBytes)==Result::Ok&&world->load(finalBytes)==Result::Ok&&world->checksum()==wrapped->checksum(),"wrapped input history snapshot round trip");
 std::cout<<"input/snapshot checks failures="<<failures<<'\n';
 return failures?1:0;
}
