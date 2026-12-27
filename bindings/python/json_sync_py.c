#include "module_internal.h"

#include "json_sync/json_sync.h"

PyObject *json_sync_py_version(PyObject *self, PyObject *args)
{
    (void)self;
    (void)args;

    return PyUnicode_FromString(json_sync_version());
}
