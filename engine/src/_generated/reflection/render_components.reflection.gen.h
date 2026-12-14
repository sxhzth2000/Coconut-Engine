#pragma once
#include "runtime\resource\res_type\components\render_components.h"

namespace Coconut{
    class VisibilityComponent;
namespace Reflection{
namespace TypeFieldReflectionOparator{
    class TypeVisibilityComponentOperator{
    public:
        static const char* getClassName(){ return "VisibilityComponent";}
        static void* constructorWithJson(const Json& json_context){
            VisibilityComponent* ret_instance= new VisibilityComponent;
            Serializer::read(json_context, *ret_instance);
            return ret_instance;
        }
        static Json writeByName(void* instance){
            return Serializer::write(*(VisibilityComponent*)instance);
        }
        // base class
        static int getVisibilityComponentBaseClassReflectionInstanceList(ReflectionInstance* &out_list, void* instance){
            int count = 0;
            
            return count;
        }
        // fields
        static const char* getFieldName_visible(){ return "visible";}
        static const char* getFieldTypeName_visible(){ return "bool";}
        static void set_visible(void* instance, void* field_value){ static_cast<VisibilityComponent*>(instance)->visible = *static_cast<bool*>(field_value);}
        static void* get_visible(void* instance){ return static_cast<void*>(&(static_cast<VisibilityComponent*>(instance)->visible));}
        static bool isArray_visible(){ return false; }

        // methods
        
    };
}//namespace TypeFieldReflectionOparator


    void TypeWrapperRegister_VisibilityComponent(){
        FieldFunctionTuple* field_function_tuple_visible=new FieldFunctionTuple(
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::set_visible,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::get_visible,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::getClassName,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::getFieldName_visible,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::getFieldTypeName_visible,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::isArray_visible);
        REGISTER_FIELD_TO_MAP("VisibilityComponent", field_function_tuple_visible);

        
        
        
        ClassFunctionTuple* class_function_tuple_VisibilityComponent=new ClassFunctionTuple(
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::getVisibilityComponentBaseClassReflectionInstanceList,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::constructorWithJson,
            &TypeFieldReflectionOparator::TypeVisibilityComponentOperator::writeByName);
        REGISTER_BASE_CLASS_TO_MAP("VisibilityComponent", class_function_tuple_VisibilityComponent);
    }
namespace TypeWrappersRegister{
    void RenderComponents()
    {
        TypeWrapperRegister_VisibilityComponent();
    }
}//namespace TypeWrappersRegister

}//namespace Reflection
}//namespace Coconut

