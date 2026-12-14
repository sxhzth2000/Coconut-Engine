#pragma once
#include "runtime\resource\res_type\components\static_mesh_component.h"

namespace Coconut{
    class StaticMeshComponent;
namespace Reflection{
namespace TypeFieldReflectionOparator{
    class TypeStaticMeshComponentOperator{
    public:
        static const char* getClassName(){ return "StaticMeshComponent";}
        static void* constructorWithJson(const Json& json_context){
            StaticMeshComponent* ret_instance= new StaticMeshComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(StaticMeshComponent*)instance);
        }
        // base class
        static int getStaticMeshComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_source(){ return "source";}
        static const char* getFieldTypeName_source(){ return "Coconut::GeometrySource";}
        static void set_source(void* instance, void* field_value){ static_cast<StaticMeshComponent*>(instance)->source = *static_cast<Coconut::GeometrySource*>(field_value);}
        static void* get_source(void* instance){ return static_cast<void*>(&(static_cast<StaticMeshComponent*>(instance)->source));}
        static bool isArray_source(){ return false; }
        static const char* getFieldName_source_path(){ return "source_path";}
        static const char* getFieldTypeName_source_path(){ return "std::string";}
        static void set_source_path(void* instance, void* field_value){ static_cast<StaticMeshComponent*>(instance)->source_path = *static_cast<std::string*>(field_value);}
        static void* get_source_path(void* instance){ return static_cast<void*>(&(static_cast<StaticMeshComponent*>(instance)->source_path));}
        static bool isArray_source_path(){ return false; }
        static const char* getFieldName_submesh_index(){ return "submesh_index";}
        static const char* getFieldTypeName_submesh_index(){ return "int32_t";}
        static void set_submesh_index(void* instance, void* field_value){ static_cast<StaticMeshComponent*>(instance)->submesh_index = *static_cast<int32_t*>(field_value);}
        static void* get_submesh_index(void* instance){ return static_cast<void*>(&(static_cast<StaticMeshComponent*>(instance)->submesh_index));}
        static bool isArray_submesh_index(){ return false; }
        static const char* getFieldName_primitive_type(){ return "primitive_type";}
        static const char* getFieldTypeName_primitive_type(){ return "uint32_t";}
        static void set_primitive_type(void* instance, void* field_value){ static_cast<StaticMeshComponent*>(instance)->primitive_type = *static_cast<uint32_t*>(field_value);}
        static void* get_primitive_type(void* instance){ return static_cast<void*>(&(static_cast<StaticMeshComponent*>(instance)->primitive_type));}
        static bool isArray_primitive_type(){ return false; }
        static const char* getFieldName_primitive_half_extents(){ return "primitive_half_extents";}
        static const char* getFieldTypeName_primitive_half_extents(){ return "glm::vec3";}
        static void set_primitive_half_extents(void* instance, void* field_value){ static_cast<StaticMeshComponent*>(instance)->primitive_half_extents = *static_cast<glm::vec3*>(field_value);}
        static void* get_primitive_half_extents(void* instance){ return static_cast<void*>(&(static_cast<StaticMeshComponent*>(instance)->primitive_half_extents));}
        static bool isArray_primitive_half_extents(){ return false; }
        static const char* getFieldName_primitive_radius(){ return "primitive_radius";}
        static const char* getFieldTypeName_primitive_radius(){ return "float";}
        static void set_primitive_radius(void* instance, void* field_value){ static_cast<StaticMeshComponent*>(instance)->primitive_radius = *static_cast<float*>(field_value);}
        static void* get_primitive_radius(void* instance){ return static_cast<void*>(&(static_cast<StaticMeshComponent*>(instance)->primitive_radius));}
        static bool isArray_primitive_radius(){ return false; }
        static const char* getFieldName_primitive_half_height(){ return "primitive_half_height";}
        static const char* getFieldTypeName_primitive_half_height(){ return "float";}
        static void set_primitive_half_height(void* instance, void* field_value){ static_cast<StaticMeshComponent*>(instance)->primitive_half_height = *static_cast<float*>(field_value);}
        static void* get_primitive_half_height(void* instance){ return static_cast<void*>(&(static_cast<StaticMeshComponent*>(instance)->primitive_half_height));}
        static bool isArray_primitive_half_height(){ return false; }
        static const char* getFieldName_base_color(){ return "base_color";}
        static const char* getFieldTypeName_base_color(){ return "glm::vec4";}
        static void set_base_color(void* instance, void* field_value){ static_cast<StaticMeshComponent*>(instance)->base_color = *static_cast<glm::vec4*>(field_value);}
        static void* get_base_color(void* instance){ return static_cast<void*>(&(static_cast<StaticMeshComponent*>(instance)->base_color));}
        static bool isArray_base_color(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_StaticMeshComponent(){
        FieldFunctionTuple* field_function_tuple_source=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::set_source,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::get_source,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldName_source,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldTypeName_source,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::isArray_source);
        REGISTER_FIELD_TO_MAP("StaticMeshComponent", field_function_tuple_source);
        FieldFunctionTuple* field_function_tuple_source_path=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::set_source_path,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::get_source_path,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldName_source_path,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldTypeName_source_path,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::isArray_source_path);
        REGISTER_FIELD_TO_MAP("StaticMeshComponent", field_function_tuple_source_path);
        FieldFunctionTuple* field_function_tuple_submesh_index=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::set_submesh_index,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::get_submesh_index,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldName_submesh_index,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldTypeName_submesh_index,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::isArray_submesh_index);
        REGISTER_FIELD_TO_MAP("StaticMeshComponent", field_function_tuple_submesh_index);
        FieldFunctionTuple* field_function_tuple_primitive_type=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::set_primitive_type,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::get_primitive_type,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldName_primitive_type,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldTypeName_primitive_type,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::isArray_primitive_type);
        REGISTER_FIELD_TO_MAP("StaticMeshComponent", field_function_tuple_primitive_type);
        FieldFunctionTuple* field_function_tuple_primitive_half_extents=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::set_primitive_half_extents,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::get_primitive_half_extents,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldName_primitive_half_extents,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldTypeName_primitive_half_extents,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::isArray_primitive_half_extents);
        REGISTER_FIELD_TO_MAP("StaticMeshComponent", field_function_tuple_primitive_half_extents);
        FieldFunctionTuple* field_function_tuple_primitive_radius=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::set_primitive_radius,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::get_primitive_radius,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldName_primitive_radius,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldTypeName_primitive_radius,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::isArray_primitive_radius);
        REGISTER_FIELD_TO_MAP("StaticMeshComponent", field_function_tuple_primitive_radius);
        FieldFunctionTuple* field_function_tuple_primitive_half_height=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::set_primitive_half_height,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::get_primitive_half_height,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldName_primitive_half_height,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldTypeName_primitive_half_height,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::isArray_primitive_half_height);
        REGISTER_FIELD_TO_MAP("StaticMeshComponent", field_function_tuple_primitive_half_height);
        FieldFunctionTuple* field_function_tuple_base_color=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::set_base_color,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::get_base_color,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldName_base_color,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getFieldTypeName_base_color,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::isArray_base_color);
        REGISTER_FIELD_TO_MAP("StaticMeshComponent", field_function_tuple_base_color);

        
        
        
        ClassFunctionTuple* class_function_tuple_StaticMeshComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::getStaticMeshComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeStaticMeshComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("StaticMeshComponent", class_function_tuple_StaticMeshComponent);
    }
namespace TypeWrappersRegister{
    void StaticMeshComponent()
    {
        TypeWrapperRegister_StaticMeshComponent();
    }
}//namespace TypeWrappersRegister

}//namespace Reflection
}//namespace Coconut

