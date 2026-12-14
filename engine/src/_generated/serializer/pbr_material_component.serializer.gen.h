#pragma once
#include "runtime\resource\res_type\components\pbr_material_component.h"

namespace Coconut{
    template<>
    Json Serializer::write(const PBRMaterialComponent& instance);
    template<>
    PBRMaterialComponent& Serializer::read(const Json& json_context, PBRMaterialComponent& instance);
}//namespace Coconut

