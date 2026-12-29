brasa_declare_module(log TARGET brasa_log PACKAGE BrasaLog)
brasa_module_dependency(log MODULE core SCOPE PUBLIC)
brasa_module_dependency(log MODULE stacktrace SCOPE PUBLIC)
brasa_module_dependency(log SYSTEM Threads TARGET Threads::Threads SCOPE PRIVATE)
