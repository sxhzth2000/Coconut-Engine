#pragma once
#include "runtime\resource\res_type\components\pbr_material_component.h"

namespace Coconut{
    class PBRMaterialComponent;
namespace Reflection{
namespace TypeFieldReflectionOparator{
    class TypePBRMaterialComponentOperator{
    public:
        static const char* getClassName(){ return "PBRMaterialComponent";}
        static void* constructorWithJson(const Json& json_context){
            PBRMaterialComponent* ret_instance= new PBRMaterialComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(PBRMaterialComponent*)instance);
        }
        // base class
        static int getPBRMaterialComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_material_index(){ return "material_index";}
        static const char* getFieldTypeName_material_index(){ return "int32_t";}
        static void set_material_index(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->material_index = *static_cast<int32_t*>(field_value);}
        static void* get_material_index(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->material_index));}
        static bool isArray_material_index(){ return false; }
        static const char* getFieldName_base_color_factor(){ return "base_color_factor";}
        static const char* getFieldTypeName_base_color_factor(){ return "glm::vec4";}
        static void set_base_color_factor(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->base_color_factor = *static_cast<glm::vec4*>(field_value);}
        static void* get_base_color_factor(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->base_color_factor));}
        static bool isArray_base_color_factor(){ return false; }
        static const char* getFieldName_emissive_factor(){ return "emissive_factor";}
        static const char* getFieldTypeName_emissive_factor(){ return "glm::vec3";}
        static void set_emissive_factor(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->emissive_factor = *static_cast<glm::vec3*>(field_value);}
        static void* get_emissive_factor(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->emissive_factor));}
        static bool isArray_emissive_factor(){ return false; }
        static const char* getFieldName_metallic_factor(){ return "metallic_factor";}
        static const char* getFieldTypeName_metallic_factor(){ return "float";}
        static void set_metallic_factor(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->metallic_factor = *static_cast<float*>(field_value);}
        static void* get_metallic_factor(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->metallic_factor));}
        static bool isArray_metallic_factor(){ return false; }
        static const char* getFieldName_roughness_factor(){ return "roughness_factor";}
        static const char* getFieldTypeName_roughness_factor(){ return "float";}
        static void set_roughness_factor(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->roughness_factor = *static_cast<float*>(field_value);}
        static void* get_roughness_factor(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->roughness_factor));}
        static bool isArray_roughness_factor(){ return false; }
        static const char* getFieldName_normal_scale(){ return "normal_scale";}
        static const char* getFieldTypeName_normal_scale(){ return "float";}
        static void set_normal_scale(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->normal_scale = *static_cast<float*>(field_value);}
        static void* get_normal_scale(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->normal_scale));}
        static bool isArray_normal_scale(){ return false; }
        static const char* getFieldName_occlusion_strength(){ return "occlusion_strength";}
        static const char* getFieldTypeName_occlusion_strength(){ return "float";}
        static void set_occlusion_strength(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->occlusion_strength = *static_cast<float*>(field_value);}
        static void* get_occlusion_strength(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->occlusion_strength));}
        static bool isArray_occlusion_strength(){ return false; }
        static const char* getFieldName_alpha_cutoff(){ return "alpha_cutoff";}
        static const char* getFieldTypeName_alpha_cutoff(){ return "float";}
        static void set_alpha_cutoff(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->alpha_cutoff = *static_cast<float*>(field_value);}
        static void* get_alpha_cutoff(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->alpha_cutoff));}
        static bool isArray_alpha_cutoff(){ return false; }
        static const char* getFieldName_alpha_mode(){ return "alpha_mode";}
        static const char* getFieldTypeName_alpha_mode(){ return "uint32_t";}
        static void set_alpha_mode(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->alpha_mode = *static_cast<uint32_t*>(field_value);}
        static void* get_alpha_mode(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->alpha_mode));}
        static bool isArray_alpha_mode(){ return false; }
        static const char* getFieldName_double_sided(){ return "double_sided";}
        static const char* getFieldTypeName_double_sided(){ return "bool";}
        static void set_double_sided(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->double_sided = *static_cast<bool*>(field_value);}
        static void* get_double_sided(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->double_sided));}
        static bool isArray_double_sided(){ return false; }
        static const char* getFieldName_has_alpha_texture(){ return "has_alpha_texture";}
        static const char* getFieldTypeName_has_alpha_texture(){ return "bool";}
        static void set_has_alpha_texture(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->has_alpha_texture = *static_cast<bool*>(field_value);}
        static void* get_has_alpha_texture(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->has_alpha_texture));}
        static bool isArray_has_alpha_texture(){ return false; }
        static const char* getFieldName_base_color_texture(){ return "base_color_texture";}
        static const char* getFieldTypeName_base_color_texture(){ return "std::string";}
        static void set_base_color_texture(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->base_color_texture = *static_cast<std::string*>(field_value);}
        static void* get_base_color_texture(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->base_color_texture));}
        static bool isArray_base_color_texture(){ return false; }
        static const char* getFieldName_metallic_roughness_texture(){ return "metallic_roughness_texture";}
        static const char* getFieldTypeName_metallic_roughness_texture(){ return "std::string";}
        static void set_metallic_roughness_texture(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->metallic_roughness_texture = *static_cast<std::string*>(field_value);}
        static void* get_metallic_roughness_texture(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->metallic_roughness_texture));}
        static bool isArray_metallic_roughness_texture(){ return false; }
        static const char* getFieldName_normal_texture(){ return "normal_texture";}
        static const char* getFieldTypeName_normal_texture(){ return "std::string";}
        static void set_normal_texture(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->normal_texture = *static_cast<std::string*>(field_value);}
        static void* get_normal_texture(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->normal_texture));}
        static bool isArray_normal_texture(){ return false; }
        static const char* getFieldName_occlusion_texture(){ return "occlusion_texture";}
        static const char* getFieldTypeName_occlusion_texture(){ return "std::string";}
        static void set_occlusion_texture(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->occlusion_texture = *static_cast<std::string*>(field_value);}
        static void* get_occlusion_texture(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->occlusion_texture));}
        static bool isArray_occlusion_texture(){ return false; }
        static const char* getFieldName_emissive_texture(){ return "emissive_texture";}
        static const char* getFieldTypeName_emissive_texture(){ return "std::string";}
        static void set_emissive_texture(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->emissive_texture = *static_cast<std::string*>(field_value);}
        static void* get_emissive_texture(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->emissive_texture));}
        static bool isArray_emissive_texture(){ return false; }
        static const char* getFieldName_dirty(){ return "dirty";}
        static const char* getFieldTypeName_dirty(){ return "bool";}
        static void set_dirty(void* instance, void* field_value){ static_cast<PBRMaterialComponent*>(instance)->dirty = *static_cast<bool*>(field_value);}
        static void* get_dirty(void* instance){ return static_cast<void*>(&(static_cast<PBRMaterialComponent*>(instance)->dirty));}
        static bool isArray_dirty(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_PBRMaterialComponent(){
        FieldFunctionTuple* field_function_tuple_material_index=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_material_index,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_material_index,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_material_index,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_material_index,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_material_index);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_material_index);
        FieldFunctionTuple* field_function_tuple_base_color_factor=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_base_color_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_base_color_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_base_color_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_base_color_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_base_color_factor);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_base_color_factor);
        FieldFunctionTuple* field_function_tuple_emissive_factor=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_emissive_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_emissive_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_emissive_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_emissive_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_emissive_factor);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_emissive_factor);
        FieldFunctionTuple* field_function_tuple_metallic_factor=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_metallic_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_metallic_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_metallic_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_metallic_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_metallic_factor);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_metallic_factor);
        FieldFunctionTuple* field_function_tuple_roughness_factor=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_roughness_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_roughness_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_roughness_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_roughness_factor,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_roughness_factor);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_roughness_factor);
        FieldFunctionTuple* field_function_tuple_normal_scale=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_normal_scale,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_normal_scale,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_normal_scale,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_normal_scale,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_normal_scale);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_normal_scale);
        FieldFunctionTuple* field_function_tuple_occlusion_strength=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_occlusion_strength,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_occlusion_strength,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_occlusion_strength,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_occlusion_strength,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_occlusion_strength);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_occlusion_strength);
        FieldFunctionTuple* field_function_tuple_alpha_cutoff=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_alpha_cutoff,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_alpha_cutoff,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_alpha_cutoff,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_alpha_cutoff,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_alpha_cutoff);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_alpha_cutoff);
        FieldFunctionTuple* field_function_tuple_alpha_mode=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_alpha_mode,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_alpha_mode,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_alpha_mode,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_alpha_mode,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_alpha_mode);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_alpha_mode);
        FieldFunctionTuple* field_function_tuple_double_sided=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_double_sided,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_double_sided,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_double_sided,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_double_sided,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_double_sided);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_double_sided);
        FieldFunctionTuple* field_function_tuple_has_alpha_texture=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_has_alpha_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_has_alpha_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_has_alpha_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_has_alpha_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_has_alpha_texture);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_has_alpha_texture);
        FieldFunctionTuple* field_function_tuple_base_color_texture=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_base_color_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_base_color_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_base_color_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_base_color_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_base_color_texture);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_base_color_texture);
        FieldFunctionTuple* field_function_tuple_metallic_roughness_texture=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_metallic_roughness_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_metallic_roughness_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_metallic_roughness_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_metallic_roughness_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_metallic_roughness_texture);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_metallic_roughness_texture);
        FieldFunctionTuple* field_function_tuple_normal_texture=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_normal_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_normal_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_normal_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_normal_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_normal_texture);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_normal_texture);
        FieldFunctionTuple* field_function_tuple_occlusion_texture=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_occlusion_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_occlusion_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_occlusion_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_occlusion_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_occlusion_texture);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_occlusion_texture);
        FieldFunctionTuple* field_function_tuple_emissive_texture=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_emissive_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_emissive_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_emissive_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_emissive_texture,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_emissive_texture);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_emissive_texture);
        FieldFunctionTuple* field_function_tuple_dirty=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::set_dirty,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::get_dirty,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldName_dirty,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getFieldTypeName_dirty,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::isArray_dirty);
        REGISTER_FIELD_TO_MAP("PBRMaterialComponent", field_function_tuple_dirty);

        
        
        
        ClassFunctionTuple* class_function_tuple_PBRMaterialComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::getPBRMaterialComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypePBRMaterialComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("PBRMaterialComponent", class_function_tuple_PBRMaterialComponent);
    }
namespace TypeWrappersRegister{
    void PbrMaterialComponent()
    {
        TypeWrapperRegister_PBRMaterialComponent();
    }
}//namespace TypeWrappersRegister

}//namespace Reflection
}//namespace Coconut

