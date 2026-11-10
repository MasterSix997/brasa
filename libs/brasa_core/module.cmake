brasa_declare_module(core TARGET brasa_core PACKAGE BrasaCore)
brasa_declare_feature(core_cpptrace DEFAULT ON)
brasa_module_dependency(core EXTERNAL cpptrace SCOPE PRIVATE FEATURE core_cpptrace)
