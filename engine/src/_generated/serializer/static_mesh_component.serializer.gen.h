#pragma once
#include "runtime\resource\res_type\components\static_mesh_component.h"

namespace Coconut{
    template<>
    Json Serializer::write(const StaticMeshComponent& instance);
    template<>
    StaticMeshComponent& Serializer::read(const Json& json_context, StaticMeshComponent& instance);
}//namespace Coconut

