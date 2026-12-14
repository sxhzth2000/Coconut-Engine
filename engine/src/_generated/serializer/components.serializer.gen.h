#pragma once
#include "runtime\resource\res_type\components\components.h"

namespace Coconut{
    template<>
    Json Serializer::write(const NameComponent& instance);
    template<>
    NameComponent& Serializer::read(const Json& json_context, NameComponent& instance);
    template<>
    Json Serializer::write(const TransformComponent& instance);
    template<>
    TransformComponent& Serializer::read(const Json& json_context, TransformComponent& instance);
    template<>
    Json Serializer::write(const VisibilityComponent& instance);
    template<>
    VisibilityComponent& Serializer::read(const Json& json_context, VisibilityComponent& instance);
    template<>
    Json Serializer::write(const CameraComponent& instance);
    template<>
    CameraComponent& Serializer::read(const Json& json_context, CameraComponent& instance);
    template<>
    Json Serializer::write(const LightComponent& instance);
    template<>
    LightComponent& Serializer::read(const Json& json_context, LightComponent& instance);
    template<>
    Json Serializer::write(const AmbientLightComponent& instance);
    template<>
    AmbientLightComponent& Serializer::read(const Json& json_context, AmbientLightComponent& instance);
    template<>
    Json Serializer::write(const PBRMaterialComponent& instance);
    template<>
    PBRMaterialComponent& Serializer::read(const Json& json_context, PBRMaterialComponent& instance);
}//namespace Coconut

