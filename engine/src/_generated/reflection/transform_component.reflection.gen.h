#pragma once
#include "runtime\resource\res_type\components\transform_component.h"

namespace Coconut{
    class TransformComponent;
namespace Reflection{
namespace TypeFieldReflectionOparator{
    class TypeTransformComponentOperator{
    public:
        static const char* getClassName(){ return "TransformComponent";}
        static void* constructorWithJson(const Json& json_context){
            TransformComponent* ret_instance= new TransformComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(TransformComponent*)instance);
        }
        // base class
        static int getTransformComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_position(){ return "position";}
        static const char* getFieldTypeName_position(){ return "glm::vec3";}
        static void set_position(void* instance, void* field_value){ static_cast<TransformComponent*>(instance)->position = *static_cast<glm::vec3*>(field_value);}
        static void* get_position(void* instance){ return static_cast<void*>(&(static_cast<TransformComponent*>(instance)->position));}
        static bool isArray_position(){ return false; }
        static const char* getFieldName_rotation(){ return "rotation";}
        static const char* getFieldTypeName_rotation(){ return "glm::vec3";}
        static void set_rotation(void* instance, void* field_value){ static_cast<TransformComponent*>(instance)->rotation = *static_cast<glm::vec3*>(field_value);}
        static void* get_rotation(void* instance){ return static_cast<void*>(&(static_cast<TransformComponent*>(instance)->rotation));}
        static bool isArray_rotation(){ return false; }
        static const char* getFieldName_scale(){ return "scale";}
        static const char* getFieldTypeName_scale(){ return "glm::vec3";}
        static void set_scale(void* instance, void* field_value){ static_cast<TransformComponent*>(instance)->scale = *static_cast<glm::vec3*>(field_value);}
        static void* get_scale(void* instance){ return static_cast<void*>(&(static_cast<TransformComponent*>(instance)->scale));}
        static bool isArray_scale(){ return false; }
        static const char* getFieldName_source_matrix(){ return "source_matrix";}
        static const char* getFieldTypeName_source_matrix(){ return "glm::mat4";}
        static void set_source_matrix(void* instance, void* field_value){ static_cast<TransformComponent*>(instance)->source_matrix = *static_cast<glm::mat4*>(field_value);}
        static void* get_source_matrix(void* instance){ return static_cast<void*>(&(static_cast<TransformComponent*>(instance)->source_matrix));}
        static bool isArray_source_matrix(){ return false; }
        static const char* getFieldName_use_source_matrix(){ return "use_source_matrix";}
        static const char* getFieldTypeName_use_source_matrix(){ return "bool";}
        static void set_use_source_matrix(void* instance, void* field_value){ static_cast<TransformComponent*>(instance)->use_source_matrix = *static_cast<bool*>(field_value);}
        static void* get_use_source_matrix(void* instance){ return static_cast<void*>(&(static_cast<TransformComponent*>(instance)->use_source_matrix));}
        static bool isArray_use_source_matrix(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_TransformComponent(){
        FieldFunctionTuple* field_function_tuple_position=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::set_position,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::get_position,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldName_position,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldTypeName_position,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::isArray_position);
        REGISTER_FIELD_TO_MAP("TransformComponent", field_function_tuple_position);
        FieldFunctionTuple* field_function_tuple_rotation=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::set_rotation,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::get_rotation,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldName_rotation,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldTypeName_rotation,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::isArray_rotation);
        REGISTER_FIELD_TO_MAP("TransformComponent", field_function_tuple_rotation);
        FieldFunctionTuple* field_function_tuple_scale=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::set_scale,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::get_scale,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldName_scale,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldTypeName_scale,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::isArray_scale);
        REGISTER_FIELD_TO_MAP("TransformComponent", field_function_tuple_scale);
        FieldFunctionTuple* field_function_tuple_source_matrix=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::set_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::get_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldName_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldTypeName_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::isArray_source_matrix);
        REGISTER_FIELD_TO_MAP("TransformComponent", field_function_tuple_source_matrix);
        FieldFunctionTuple* field_function_tuple_use_source_matrix=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::set_use_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::get_use_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldName_use_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getFieldTypeName_use_source_matrix,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::isArray_use_source_matrix);
        REGISTER_FIELD_TO_MAP("TransformComponent", field_function_tuple_use_source_matrix);

        
        
        
        ClassFunctionTuple* class_function_tuple_TransformComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::getTransformComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeTransformComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("TransformComponent", class_function_tuple_TransformComponent);
    }
namespace TypeWrappersRegister{
    void TransformComponent()
    {
        TypeWrapperRegister_TransformComponent();
    }
}//namespace TypeWrappersRegister

}//namespace Reflection
}//namespace Coconut

