#pragma once
#include "runtime\resource\res_type\components\texture_ref_component.h"

namespace Coconut{
    template<>
    Json Serializer::write(const TextureRefComponent& instance);
    template<>
    TextureRefComponent& Serializer::read(const Json& json_context, TextureRefComponent& instance);
}//namespace Coconut

