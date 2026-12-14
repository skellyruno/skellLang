#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include "rune_lexer.h"
#include "rune_expression.h"

static PyObject* tokenize(PyObject*, PyObject* source) {
    if (!PyUnicode_Check(source)) {
        PyErr_SetString(PyExc_TypeError,"Rune source must be text");
        return nullptr;
    }
    // Non-ASCII code points cannot match the reference grammar. Retain
    // reference error precedence by lexing UTF-8 bytes in their original order.
    Py_ssize_t size=0;
    const char* data=PyUnicode_AsUTF8AndSize(source,&size);
    if (!data) return nullptr;
    skell::Token spans[128];
    std::size_t count=0;
    const auto status=skell::lex_rune(data,static_cast<std::size_t>(size),spans,128,count);
    if (status!=skell::LexStatus::ok) {
        PyErr_SetString(PyExc_ValueError,status==skell::LexStatus::limit
            ? "Rune 2 token budget exceeded" : "invalid Rune 2 expression token");
        return nullptr;
    }
    PyObject* list=PyList_New(static_cast<Py_ssize_t>(count));
    if (!list) return nullptr;
    for (std::size_t i=0;i<count;++i) {
        PyObject* token=PyUnicode_FromStringAndSize(data+spans[i].start,
            static_cast<Py_ssize_t>(spans[i].size));
        if (!token) {Py_DECREF(list);return nullptr;}
        PyList_SET_ITEM(list,static_cast<Py_ssize_t>(i),token);
    }
    return list;
}
static PyObject* parse_arithmetic(PyObject*, PyObject* source) {
    Py_ssize_t size=0;
    const char* data=PyUnicode_AsUTF8AndSize(source,&size);
    if(!data)return nullptr;
    if(size>512)Py_RETURN_NONE;
    skell::Token tokens[128];
    std::size_t count=0;
    if(skell::lex_rune(data,static_cast<std::size_t>(size),tokens,128,count)!=skell::LexStatus::ok)
        Py_RETURN_NONE;
    skell::ArithmeticParser p{data,tokens,count};
    int root=p.expr();
    if(root<0 || p.pos!=count || root!=p.used-1)Py_RETURN_NONE;
    PyObject* result=PyList_New(p.used);
    if(!result)return nullptr;
    for(int i=0;i<p.used;++i){
        const auto& n=p.nodes[i];
        PyObject* args=PyTuple_New(n.argc);
        if(!args){Py_DECREF(result);return nullptr;}
        for(int j=0;j<n.argc;++j){
            PyObject* index=PyLong_FromLong(n.args[j]);
            if(!index){Py_DECREF(args);Py_DECREF(result);return nullptr;}
            PyTuple_SET_ITEM(args,j,index);
        }
        PyObject* token=PyUnicode_FromStringAndSize(data+n.token.start,
                                                   static_cast<Py_ssize_t>(n.token.size));
        if(!token){Py_DECREF(args);Py_DECREF(result);return nullptr;}
        PyObject* item=Py_BuildValue("(iNN)",static_cast<int>(n.op),token,args);
        if(!item){Py_DECREF(result);return nullptr;}
        PyList_SET_ITEM(result,i,item);
    }
    return result;
}
static PyMethodDef methods[]={
    {"parse_arithmetic",parse_arithmetic,METH_O,"Parse bounded arithmetic syntax."},
    {"tokenize",tokenize,METH_O,"Tokenize bounded Rune expressions."},
    {nullptr,nullptr,0,nullptr}
};
static PyModuleDef module={PyModuleDef_HEAD_INIT,"_native_lexer",nullptr,-1,methods,
    nullptr,nullptr,nullptr,nullptr};
PyMODINIT_FUNC PyInit__native_lexer() {return PyModule_Create(&module);}
