// Fighters turning to face each other through sprite_facing.hpp: any facing
// count, and no snapping when they stand on the same spot.
#include "../Source/Core/sprite_facing.hpp"
#include <cassert>
#include <limits>
int main(){
 using mtb::sprites::face_toward;
 using mtb::sprites::facing_from_direction;
 const double nan=std::numeric_limits<double>::quiet_NaN();
 // One facing: always 0.
 assert(face_toward(0,100,1,0)==0&&face_toward(100,0,1,7)==0&&face_toward(0,0,0,3)==0);
 // Eight and four way atlases match facing_from_direction: east 0, west half way.
 for(unsigned n:{4u,8u}){
  unsigned east=99,west=99;
  assert(facing_from_direction(1,0,n,east)&&facing_from_direction(-1,0,n,west));
  assert(face_toward(10,200,n,3)==east&&east==0);
  assert(face_toward(200,10,n,0)==west&&west==n/2);
 }
 // Two way (left/right) and other counts turn too; facing_from_direction
 // alone refuses these, which is why the fighting preview needs this helper.
 unsigned unused=0;
 assert(!facing_from_direction(-1,0,2,unused));
 assert(face_toward(10,200,2,1)==0&&face_toward(200,10,2,0)==1);
 assert(face_toward(200,10,6,0)==3);
 // Standing on the same spot keeps the current facing, so two fighters do not
 // both snap west (the old preview rule turned both to facings/2).
 assert(face_toward(150,150,8,0)==0&&face_toward(150,150,8,4)==4);
 assert(face_toward(150,150,2,1)==1);
 // A facing out of range for this atlas (after a roster swap) is reset to 0.
 assert(face_toward(150,150,4,6)==0);
 // Bad positions keep the facing rather than flipping.
 assert(face_toward(nan,10,8,4)==4&&face_toward(10,nan,8,0)==0);
 assert(face_toward(std::numeric_limits<double>::infinity(),10,8,4)==4);
 // Two fighters crossing over: each turns once, at the crossing, never both
 // facing the same way while apart.
 unsigned a=0,b=4;
 for(int step=0;step<=40;++step){
  const double ax=100+step*10.0,bx=300;
  a=face_toward(ax,bx,8,a);b=face_toward(bx,ax,8,b);
  if(ax!=bx)assert(a!=b);
  if(ax<bx)assert(a==0&&b==4);
  if(ax>bx)assert(a==4&&b==0);
 }
 return 0;
}
