#pragma once
#include "_generated\serializer\static_mesh_component.serializer.gen.h"
#include "_generated\serializer\pbr_material_component.serializer.gen.h"
#include "_generated\serializer\reflection_test_component.serializer.gen.h"
#include "_generated\serializer\meta_example.serializer.gen.h"
#include "_generated\serializer\light_component.serializer.gen.h"
#include "_generated\serializer\player.serializer.gen.h"
#include "_generated\serializer\camera_component.serializer.gen.h"
#include "_generated\serializer\texture_ref_component.serializer.gen.h"
#include "_generated\serializer\name_component.serializer.gen.h"
#include "_generated\serializer\transform_component.serializer.gen.h"
#include "_generated\serializer\render_components.serializer.gen.h"
#include "_generated\serializer\rigid_body_component.serializer.gen.h"
namespace Coconut{
    template<>
    Json Serializer::write(const StaticMeshComponent& instance){
        Json ret_context = Json::object();
        
        ret_context["source"] = Serializer::write(instance.source);
        ret_context["source_path"] = Serializer::write(instance.source_path);
        ret_context["primitive_type"] = Serializer::write(instance.primitive_type);
        ret_context["primitive_half_extents"] = Serializer::write(instance.primitive_half_extents);
        ret_context["primitive_radius"] = Serializer::write(instance.primitive_radius);
        ret_context["primitive_half_height"] = Serializer::write(instance.primitive_half_height);
        ret_context["base_color"] = Serializer::write(instance.base_color);
        return ret_context;
    }
    template<>
    StaticMeshComponent& Serializer::read(const Json& json_context, StaticMeshComponent& instance){
        assert(json_context.is_object());
        
        if(!json_context["source"].is_null()){
            Serializer::read(json_context["source"], instance.source);
        }
        if(!json_context["source_path"].is_null()){
            Serializer::read(json_context["source_path"], instance.source_path);
        }
        if(!json_context["primitive_type"].is_null()){
            Serializer::read(json_context["primitive_type"], instance.primitive_type);
        }
        if(!json_context["primitive_half_extents"].is_null()){
            Serializer::read(json_context["primitive_half_extents"], instance.primitive_half_extents);
        }
        if(!json_context["primitive_radius"].is_null()){
            Serializer::read(json_context["primitive_radius"], instance.primitive_radius);
        }
        if(!json_context["primitive_half_height"].is_null()){
            Serializer::read(json_context["primitive_half_height"], instance.primitive_half_height);
        }
        if(!json_context["base_color"].is_null()){
            Serializer::read(json_context["base_color"], instance.base_color);
        }
        return instance;
    }
    template<>
    Json Serializer::write(const PBRMaterialComponent& instance){
        Json ret_context = Json::object();
        
        ret_context["material_index"] = Serializer::write(instance.material_index);
        ret_context["base_color_factor"] = Serializer::write(instance.base_color_factor);
        ret_context["emissive_factor"] = Serializer::write(instance.emissive_factor);
        ret_context["metallic_factor"] = Serializer::write(instance.metallic_factor);
        ret_context["roughness_factor"] = Serializer::write(instance.roughness_factor);
        ret_context["normal_scale"] = Serializer::write(instance.normal_scale);
        ret_context["occlusion_strength"] = Serializer::write(instance.occlusion_strength);
        ret_context["alpha_cutoff"] = Serializer::write(instance.alpha_cutoff);
        ret_context["alpha_mode"] = Serializer::write(instance.alpha_mode);
        ret_context["double_sided"] = Serializer::write(instance.double_sided);
        ret_context["has_alpha_texture"] = Serializer::write(instance.has_alpha_texture);
        ret_context["base_color_texture"] = Serializer::write(instance.base_color_texture);
        ret_context["metallic_roughness_texture"] = Serializer::write(instance.metallic_roughness_texture);
        ret_context["normal_texture"] = Serializer::write(instance.normal_texture);
        ret_context["occlusion_texture"] = Serializer::write(instance.occlusion_texture);
        ret_context["emissive_texture"] = Serializer::write(instance.emissive_texture);
        ret_context["dirty"] = Serializer::write(instance.dirty);
        return ret_context;
    }
    template<>
    PBRMaterialComponent& Serializer::read(const Json& json_context, PBRMaterialComponent& instance){
        assert(json_context.is_object());
        
        if(!json_context["material_index"].is_null()){
            Serializer::read(json_context["material_index"], instance.material_index);
        }
        if(!json_context["base_color_factor"].is_null()){
            Serializer::read(json_context["base_color_factor"], instance.base_color_factor);
        }
        if(!json_context["emissive_factor"].is_null()){
            Serializer::read(json_context["emissive_factor"], instance.emissive_factor);
        }
        if(!json_context["metallic_factor"].is_null()){
            Serializer::read(json_context["metallic_factor"], instance.metallic_factor);
        }
        if(!json_context["roughness_factor"].is_null()){
            Serializer::read(json_context["roughness_factor"], instance.roughness_factor);
        }
        if(!json_context["normal_scale"].is_null()){
            Serializer::read(json_context["normal_scale"], instance.normal_scale);
        }
        if(!json_context["occlusion_strength"].is_null()){
            Serializer::read(json_context["occlusion_strength"], instance.occlusion_strength);
        }
        if(!json_context["alpha_cutoff"].is_null()){
            Serializer::read(json_context["alpha_cutoff"], instance.alpha_cutoff);
        }
        if(!json_context["alpha_mode"].is_null()){
            Serializer::read(json_context["alpha_mode"], instance.alpha_mode);
        }
        if(!json_context["double_sided"].is_null()){
            Serializer::read(json_context["double_sided"], instance.double_sided);
        }
        if(!json_context["has_alpha_texture"].is_null()){
            Serializer::read(json_context["has_alpha_texture"], instance.has_alpha_texture);
        }
        if(!json_context["base_color_texture"].is_null()){
            Serializer::read(json_context["base_color_texture"], instance.base_color_texture);
        }
        if(!json_context["metallic_roughness_texture"].is_null()){
            Serializer::read(json_context["metallic_roughness_texture"], instance.metallic_roughness_texture);
        }
        if(!json_context["normal_texture"].is_null()){
            Serializer::read(json_context["normal_texture"], instance.normal_texture);
        }
        if(!json_context["occlusion_texture"].is_null()){
            Serializer::read(json_context["occlusion_texture"], instance.occlusion_texture);
        }
        if(!json_context["emissive_texture"].is_null()){
            Serializer::read(json_context["emissive_texture"], instance.emissive_texture);
        }
        if(!json_context["dirty"].is_null()){
            Serializer::read(json_context["dirty"], instance.dirty);
        }
        return instance;
    }
    template<>
    Json Serializer::write(const ReflectionTestComponent& instance){
        Json ret_context = Json::object();
        
        ret_context["float_value"] = Serializer::write(instance.float_value);
        ret_context["int_value"] = Serializer::write(instance.int_value);
        ret_context["uint_value"] = Serializer::write(instance.uint_value);
        ret_context["bool_value"] = Serializer::write(instance.bool_value);
        ret_context["text_value"] = Serializer::write(instance.text_value);
        ret_context["vec2_value"] = Serializer::write(instance.vec2_value);
        ret_context["vec3_value"] = Serializer::write(instance.vec3_value);
        ret_context["vec4_value"] = Serializer::write(instance.vec4_value);
        ret_context["mode"] = Serializer::write(instance.mode);
        ret_context["double_value"] = Serializer::write(instance.double_value);
        return ret_context;
    }
    template<>
    ReflectionTestComponent& Serializer::read(const Json& json_context, ReflectionTestComponent& instance){
        assert(json_context.is_object());
        
        if(!json_context["float_value"].is_null()){
            Serializer::read(json_context["float_value"], instance.float_value);
        }
        if(!json_context["int_value"].is_null()){
            Serializer::read(json_context["int_value"], instance.int_value);
        }
        if(!json_context["uint_value"].is_null()){
            Serializer::read(json_context["uint_value"], instance.uint_value);
        }
        if(!json_context["bool_value"].is_null()){
            Serializer::read(json_context["bool_value"], instance.bool_value);
        }
        if(!json_context["text_value"].is_null()){
            Serializer::read(json_context["text_value"], instance.text_value);
        }
        if(!json_context["vec2_value"].is_null()){
            Serializer::read(json_context["vec2_value"], instance.vec2_value);
        }
        if(!json_context["vec3_value"].is_null()){
            Serializer::read(json_context["vec3_value"], instance.vec3_value);
        }
        if(!json_context["vec4_value"].is_null()){
            Serializer::read(json_context["vec4_value"], instance.vec4_value);
        }
        if(!json_context["mode"].is_null()){
            Serializer::read(json_context["mode"], instance.mode);
        }
        if(!json_context["double_value"].is_null()){
            Serializer::read(json_context["double_value"], instance.double_value);
        }
        return instance;
    }
    template<>
    Json Serializer::write(const BaseTest& instance){
        Json ret_context = Json::object();
        
        ret_context["int"] = Serializer::write(instance.m_int);
        Json m_int_vector_json = Json::array();
        for (auto& item : instance.m_int_vector){
            m_int_vector_json.push_back(Serializer::write(item));
        }
        ret_context["int_vector"] = m_int_vector_json;
        
        return ret_context;
    }
    template<>
    BaseTest& Serializer::read(const Json& json_context, BaseTest& instance){
        assert(json_context.is_object());
        
        if(!json_context["int"].is_null()){
            Serializer::read(json_context["int"], instance.m_int);
        }
        if(!json_context["int_vector"].is_null()){
            assert(json_context["int_vector"].is_array());
            const auto& array_m_int_vector = json_context["int_vector"];
            instance.m_int_vector.resize(array_m_int_vector.size());
            for (size_t index=0; index < array_m_int_vector.size();++index){
                Serializer::read(array_m_int_vector[index], instance.m_int_vector[index]);
            }
        }
        return instance;
    }
    template<>
    Json Serializer::write(const Test1& instance){
        Json ret_context = Json::object();
        auto&&  json_context_0 = Serializer::write(*(Coconut::BaseTest*)&instance);
        assert(json_context_0.is_object());
        // 合并基类的字段
        for (auto it = json_context_0.begin(); it != json_context_0.end(); ++it) {
            ret_context[it.key()] = it.value();
        }
        ret_context["char"] = Serializer::write(instance.m_char);
        return ret_context;
    }
    template<>
    Test1& Serializer::read(const Json& json_context, Test1& instance){
        assert(json_context.is_object());
        Serializer::read(json_context,*(Coconut::BaseTest*)&instance);
        if(!json_context["char"].is_null()){
            Serializer::read(json_context["char"], instance.m_char);
        }
        return instance;
    }
    template<>
    Json Serializer::write(const Test2& instance){
        Json ret_context = Json::object();
        auto&&  json_context_0 = Serializer::write(*(Coconut::BaseTest*)&instance);
        assert(json_context_0.is_object());
        // 合并基类的字段
        for (auto it = json_context_0.begin(); it != json_context_0.end(); ++it) {
            ret_context[it.key()] = it.value();
        }
        Json m_test_base_array_json = Json::array();
        for (auto& item : instance.m_test_base_array){
            m_test_base_array_json.push_back(Serializer::write(item));
        }
        ret_context["test_base_array"] = m_test_base_array_json;
        
        return ret_context;
    }
    template<>
    Test2& Serializer::read(const Json& json_context, Test2& instance){
        assert(json_context.is_object());
        Serializer::read(json_context,*(Coconut::BaseTest*)&instance);
        if(!json_context["test_base_array"].is_null()){
            assert(json_context["test_base_array"].is_array());
            const auto& array_m_test_base_array = json_context["test_base_array"];
            instance.m_test_base_array.resize(array_m_test_base_array.size());
            for (size_t index=0; index < array_m_test_base_array.size();++index){
                Serializer::read(array_m_test_base_array[index], instance.m_test_base_array[index]);
            }
        }
        return instance;
    }
    template<>
    Json Serializer::write(const LightComponent& instance){
        Json ret_context = Json::object();
        
        ret_context["type"] = Serializer::write(instance.type);
        ret_context["color"] = Serializer::write(instance.color);
        ret_context["intensity"] = Serializer::write(instance.intensity);
        ret_context["direction"] = Serializer::write(instance.direction);
        ret_context["position"] = Serializer::write(instance.position);
        ret_context["range"] = Serializer::write(instance.range);
        ret_context["enabled"] = Serializer::write(instance.enabled);
        return ret_context;
    }
    template<>
    LightComponent& Serializer::read(const Json& json_context, LightComponent& instance){
        assert(json_context.is_object());
        
        if(!json_context["type"].is_null()){
            Serializer::read(json_context["type"], instance.type);
        }
        if(!json_context["color"].is_null()){
            Serializer::read(json_context["color"], instance.color);
        }
        if(!json_context["intensity"].is_null()){
            Serializer::read(json_context["intensity"], instance.intensity);
        }
        if(!json_context["direction"].is_null()){
            Serializer::read(json_context["direction"], instance.direction);
        }
        if(!json_context["position"].is_null()){
            Serializer::read(json_context["position"], instance.position);
        }
        if(!json_context["range"].is_null()){
            Serializer::read(json_context["range"], instance.range);
        }
        if(!json_context["enabled"].is_null()){
            Serializer::read(json_context["enabled"], instance.enabled);
        }
        return instance;
    }
    template<>
    Json Serializer::write(const AmbientLightComponent& instance){
        Json ret_context = Json::object();
        
        ret_context["color"] = Serializer::write(instance.color);
        ret_context["intensity"] = Serializer::write(instance.intensity);
        return ret_context;
    }
    template<>
    AmbientLightComponent& Serializer::read(const Json& json_context, AmbientLightComponent& instance){
        assert(json_context.is_object());
        
        if(!json_context["color"].is_null()){
            Serializer::read(json_context["color"], instance.color);
        }
        if(!json_context["intensity"].is_null()){
            Serializer::read(json_context["intensity"], instance.intensity);
        }
        return instance;
    }
    template<>
    Json Serializer::write(const Player& instance){
        Json ret_context = Json::object();
        
        ret_context["name"] = Serializer::write(instance.name);
        ret_context["level"] = Serializer::write(instance.level);
        ret_context["health"] = Serializer::write(instance.health);
        Json scores_json = Json::array();
        for (auto& item : instance.scores){
            scores_json.push_back(Serializer::write(item));
        }
        ret_context["scores"] = scores_json;
        
        return ret_context;
    }
    template<>
    Player& Serializer::read(const Json& json_context, Player& instance){
        assert(json_context.is_object());
        
        if(!json_context["name"].is_null()){
            Serializer::read(json_context["name"], instance.name);
        }
        if(!json_context["level"].is_null()){
            Serializer::read(json_context["level"], instance.level);
        }
        if(!json_context["health"].is_null()){
            Serializer::read(json_context["health"], instance.health);
        }
        if(!json_context["scores"].is_null()){
            assert(json_context["scores"].is_array());
            const auto& array_scores = json_context["scores"];
            instance.scores.resize(array_scores.size());
            for (size_t index=0; index < array_scores.size();++index){
                Serializer::read(array_scores[index], instance.scores[index]);
            }
        }
        return instance;
    }
    template<>
    Json Serializer::write(const CameraComponent& instance){
        Json ret_context = Json::object();
        
        ret_context["fov_degrees"] = Serializer::write(instance.fov_degrees);
        ret_context["near_plane"] = Serializer::write(instance.near_plane);
        ret_context["far_plane"] = Serializer::write(instance.far_plane);
        ret_context["move_speed"] = Serializer::write(instance.move_speed);
        ret_context["mouse_sensitivity"] = Serializer::write(instance.mouse_sensitivity);
        ret_context["boost_multiplier"] = Serializer::write(instance.boost_multiplier);
        ret_context["computed_eye"] = Serializer::write(instance.computed_eye);
        ret_context["view_matrix"] = Serializer::write(instance.view_matrix);
        ret_context["projection_matrix"] = Serializer::write(instance.projection_matrix);
        return ret_context;
    }
    template<>
    CameraComponent& Serializer::read(const Json& json_context, CameraComponent& instance){
        assert(json_context.is_object());
        
        if(!json_context["fov_degrees"].is_null()){
            Serializer::read(json_context["fov_degrees"], instance.fov_degrees);
        }
        if(!json_context["near_plane"].is_null()){
            Serializer::read(json_context["near_plane"], instance.near_plane);
        }
        if(!json_context["far_plane"].is_null()){
            Serializer::read(json_context["far_plane"], instance.far_plane);
        }
        if(!json_context["move_speed"].is_null()){
            Serializer::read(json_context["move_speed"], instance.move_speed);
        }
        if(!json_context["mouse_sensitivity"].is_null()){
            Serializer::read(json_context["mouse_sensitivity"], instance.mouse_sensitivity);
        }
        if(!json_context["boost_multiplier"].is_null()){
            Serializer::read(json_context["boost_multiplier"], instance.boost_multiplier);
        }
        if(!json_context["computed_eye"].is_null()){
            Serializer::read(json_context["computed_eye"], instance.computed_eye);
        }
        if(!json_context["view_matrix"].is_null()){
            Serializer::read(json_context["view_matrix"], instance.view_matrix);
        }
        if(!json_context["projection_matrix"].is_null()){
            Serializer::read(json_context["projection_matrix"], instance.projection_matrix);
        }
        return instance;
    }
    template<>
    Json Serializer::write(const TextureRefComponent& instance){
        Json ret_context = Json::object();
        
        ret_context["base_color_index"] = Serializer::write(instance.base_color_index);
        ret_context["metallic_roughness_index"] = Serializer::write(instance.metallic_roughness_index);
        ret_context["normal_index"] = Serializer::write(instance.normal_index);
        ret_context["occlusion_index"] = Serializer::write(instance.occlusion_index);
        ret_context["emissive_index"] = Serializer::write(instance.emissive_index);
        return ret_context;
    }
    template<>
    TextureRefComponent& Serializer::read(const Json& json_context, TextureRefComponent& instance){
        assert(json_context.is_object());
        
        if(!json_context["base_color_index"].is_null()){
            Serializer::read(json_context["base_color_index"], instance.base_color_index);
        }
        if(!json_context["metallic_roughness_index"].is_null()){
            Serializer::read(json_context["metallic_roughness_index"], instance.metallic_roughness_index);
        }
        if(!json_context["normal_index"].is_null()){
            Serializer::read(json_context["normal_index"], instance.normal_index);
        }
        if(!json_context["occlusion_index"].is_null()){
            Serializer::read(json_context["occlusion_index"], instance.occlusion_index);
        }
        if(!json_context["emissive_index"].is_null()){
            Serializer::read(json_context["emissive_index"], instance.emissive_index);
        }
        return instance;
    }
    template<>
    Json Serializer::write(const NameComponent& instance){
        Json ret_context = Json::object();
        
        ret_context["name"] = Serializer::write(instance.name);
        return ret_context;
    }
    template<>
    NameComponent& Serializer::read(const Json& json_context, NameComponent& instance){
        assert(json_context.is_object());
        
        if(!json_context["name"].is_null()){
            Serializer::read(json_context["name"], instance.name);
        }
        return instance;
    }
    template<>
    Json Serializer::write(const TransformComponent& instance){
        Json ret_context = Json::object();
        
        ret_context["position"] = Serializer::write(instance.position);
        ret_context["rotation"] = Serializer::write(instance.rotation);
        ret_context["scale"] = Serializer::write(instance.scale);
        ret_context["source_matrix"] = Serializer::write(instance.source_matrix);
        ret_context["use_source_matrix"] = Serializer::write(instance.use_source_matrix);
        return ret_context;
    }
    template<>
    TransformComponent& Serializer::read(const Json& json_context, TransformComponent& instance){
        assert(json_context.is_object());
        
        if(!json_context["position"].is_null()){
            Serializer::read(json_context["position"], instance.position);
        }
        if(!json_context["rotation"].is_null()){
            Serializer::read(json_context["rotation"], instance.rotation);
        }
        if(!json_context["scale"].is_null()){
            Serializer::read(json_context["scale"], instance.scale);
        }
        if(!json_context["source_matrix"].is_null()){
            Serializer::read(json_context["source_matrix"], instance.source_matrix);
        }
        if(!json_context["use_source_matrix"].is_null()){
            Serializer::read(json_context["use_source_matrix"], instance.use_source_matrix);
        }
        return instance;
    }
    template<>
    Json Serializer::write(const VisibilityComponent& instance){
        Json ret_context = Json::object();
        
        ret_context["visible"] = Serializer::write(instance.visible);
        return ret_context;
    }
    template<>
    VisibilityComponent& Serializer::read(const Json& json_context, VisibilityComponent& instance){
        assert(json_context.is_object());
        
        if(!json_context["visible"].is_null()){
            Serializer::read(json_context["visible"], instance.visible);
        }
        return instance;
    }
    template<>
    Json Serializer::write(const RigidBodyComponent& instance){
        Json ret_context = Json::object();
        
        ret_context["motion_type"] = Serializer::write(instance.motion_type);
        ret_context["shape_type"] = Serializer::write(instance.shape_type);
        ret_context["half_extents"] = Serializer::write(instance.half_extents);
        ret_context["collider_offset"] = Serializer::write(instance.collider_offset);
        ret_context["radius"] = Serializer::write(instance.radius);
        ret_context["half_height"] = Serializer::write(instance.half_height);
        ret_context["mass"] = Serializer::write(instance.mass);
        ret_context["friction"] = Serializer::write(instance.friction);
        ret_context["restitution"] = Serializer::write(instance.restitution);
        ret_context["linear_damping"] = Serializer::write(instance.linear_damping);
        ret_context["angular_damping"] = Serializer::write(instance.angular_damping);
        ret_context["gravity_factor"] = Serializer::write(instance.gravity_factor);
        ret_context["linear_velocity"] = Serializer::write(instance.linear_velocity);
        ret_context["angular_velocity"] = Serializer::write(instance.angular_velocity);
        return ret_context;
    }
    template<>
    RigidBodyComponent& Serializer::read(const Json& json_context, RigidBodyComponent& instance){
        assert(json_context.is_object());
        
        if(!json_context["motion_type"].is_null()){
            Serializer::read(json_context["motion_type"], instance.motion_type);
        }
        if(!json_context["shape_type"].is_null()){
            Serializer::read(json_context["shape_type"], instance.shape_type);
        }
        if(!json_context["half_extents"].is_null()){
            Serializer::read(json_context["half_extents"], instance.half_extents);
        }
        if(!json_context["collider_offset"].is_null()){
            Serializer::read(json_context["collider_offset"], instance.collider_offset);
        }
        if(!json_context["radius"].is_null()){
            Serializer::read(json_context["radius"], instance.radius);
        }
        if(!json_context["half_height"].is_null()){
            Serializer::read(json_context["half_height"], instance.half_height);
        }
        if(!json_context["mass"].is_null()){
            Serializer::read(json_context["mass"], instance.mass);
        }
        if(!json_context["friction"].is_null()){
            Serializer::read(json_context["friction"], instance.friction);
        }
        if(!json_context["restitution"].is_null()){
            Serializer::read(json_context["restitution"], instance.restitution);
        }
        if(!json_context["linear_damping"].is_null()){
            Serializer::read(json_context["linear_damping"], instance.linear_damping);
        }
        if(!json_context["angular_damping"].is_null()){
            Serializer::read(json_context["angular_damping"], instance.angular_damping);
        }
        if(!json_context["gravity_factor"].is_null()){
            Serializer::read(json_context["gravity_factor"], instance.gravity_factor);
        }
        if(!json_context["linear_velocity"].is_null()){
            Serializer::read(json_context["linear_velocity"], instance.linear_velocity);
        }
        if(!json_context["angular_velocity"].is_null()){
            Serializer::read(json_context["angular_velocity"], instance.angular_velocity);
        }
        return instance;
    }

}

