#define PY_SSIZE_T_CLEAN
#include <Python.h>
#include "rune_lexer.h"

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
static PyMethodDef methods[]={
    {"tokenize",tokenize,METH_O,"Tokenize bounded Rune expressions."},
    {nullptr,nullptr,0,nullptr}
};
static PyModuleDef module={PyModuleDef_HEAD_INIT,"_native_lexer",nullptr,-1,methods,
    nullptr,nullptr,nullptr,nullptr};
PyMODINIT_FUNC PyInit__native_lexer() {return PyModule_Create(&module);}
