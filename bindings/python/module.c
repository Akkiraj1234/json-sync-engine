#include <Python.h>

#include "module_internal.h"

static PyMethodDef json_sync_methods[] = {
    {"version", json_sync_py_version, METH_NOARGS,
     PyDoc_STR("Return the native library version string.")},
    {"decoder_status", json_sync_decoder_py_status, METH_NOARGS,
     PyDoc_STR("Return the current decoder implementation status.")},
    {NULL, NULL, 0, NULL}
};

static struct PyModuleDef json_sync_module = {
    PyModuleDef_HEAD_INIT,
    .m_name = "json_sync._core",
    .m_doc = "CPython extension for the JSON Sync Engine.",
    .m_size = -1,
    .m_methods = json_sync_methods,
};

PyMODINIT_FUNC PyInit__core(void)
{
    return PyModule_Create(&json_sync_module);
}
