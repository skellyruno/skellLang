"""Native compiler components; portable Python reference remains available."""
from setuptools import Extension, setup

setup(ext_modules=[Extension("skelllang._native_lexer",
                             ["native/compiler/python_lexer.cpp"],
                             depends=["native/compiler/rune_lexer.h","native/compiler/rune_expression.h","native/compiler/rune_semantics.h"],
                             language="c++", optional=True)])
