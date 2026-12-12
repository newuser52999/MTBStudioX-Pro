#include "../Source/Core/sprite_vertex_batch.hpp"
int main(){
 using namespace mtb::sprites;
 Quad a{1,{}},b{2,{}};
 VertexBatch batch;
 if(!prepare_batch({a,a,b,a},batch)||batch.vertices.size()!=24||batch.ranges.size()!=3)return 1;
 if(batch.ranges[0].count!=12||batch.ranges[1].first!=12||batch.ranges[2].first!=18)return 2;
 if(prepare_batch({a,a},batch,6)||batch.vertices.size()!=24)return 3;
 if(!prepare_batch({},batch)||!batch.vertices.empty())return 4;
 return 0;
}
