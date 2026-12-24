#pragma once
#include "character_generation.hpp"
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>

namespace mtb::character {
// Produces an editable character document, not a GLB mesh.
// The caller can persist this through its existing document save workflow.
inline bool generate_character_document(const GenerationRequest& request,std::string& document){
 CharacterModel next;
 if(!generate_character(request,next))return false;
 std::ostringstream stream;
 stream.imbue(std::locale::classic());
 stream<<std::setprecision(std::numeric_limits<double>::max_digits10);
 if(!next.save(stream))return false;
 document=stream.str();return true;
}
inline bool load_character_document(const std::string& document,CharacterModel& output){
 if(document.size()>65536)return false;
 std::istringstream stream(document);
 stream.imbue(std::locale::classic());
 CharacterModel next;
 if(!CharacterModel::load(stream,next))return false;
 stream>>std::ws;
 if(!stream.eof())return false;
 output=std::move(next);return true;
}
}
