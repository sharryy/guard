"""
guardlib - a small helper layer for writing guardcc (Part 2).

This module hides tree-sitter behind a handful of plain functions so you can
focus on the control-flow-integrity logic, not on parsing C. You never touch a
syntax tree node directly: every function here takes a `Source` and gives you
back plain data - names, booleans, byte offsets - and a `Rewrite` object lets
you insert and replace text by offset without worrying about edits shifting
each other.

Typical use in guardcc:

    from guardlib import Source, Rewrite

    def instrument(code: bytes) -> bytes:
        src = Source(code)
        rw  = Rewrite(code)
        # ... call the queries below and record edits on rw ...
        return rw.result()

The queries you will need:

    src.functions()                 -> list[Func]
    src.calls()                     -> list[Call]
    src.returns_in(func)            -> list[Return]
    src.address_taken_functions()   -> list[str]
    src.registration_declarations(names) -> list[str]
    src.has_include("guard.h")      -> bool

A Func has:   .name, .body_open (offset just after '{'),
              .body_close (offset of the closing '}'),
              .is_void, .is_main, .falls_off_end
A Call has:   .is_indirect, .callee_start, .callee_end, .callee_text
A Return has: .start, .end, .has_value, .value_start, .value_end

A Rewrite has:  .insert(at, text)   and   .replace(start, end, text)
                .result()           applies every edit and returns bytes.

Everything about awkward C declarators (for example telling a function pointer
variable apart from a function that returns a function pointer) is handled for
you inside this module.
"""
from dataclasses import dataclass

import tree_sitter_c as _tsc
from tree_sitter import Language as _Language, Parser as _Parser

_C = _Language(_tsc.language())
_PARSER = _Parser(_C)


# ==========================================================================
# Plain-data views handed to student code
# ==========================================================================
@dataclass
class Func:
    name: str
    body_open: int       # byte offset just AFTER the opening '{'
    body_close: int      # byte offset OF the closing '}'
    is_void: bool
    is_main: bool
    falls_off_end: bool  # True if control can run off the end (no final return)


@dataclass
class Call:
    is_indirect: bool
    callee_start: int    # byte offset where the callee expression begins
    callee_end: int      # byte offset just after the callee expression
    callee_text: str


@dataclass
class Return:
    start: int           # offset of the 'return' keyword
    end: int             # offset just after the ';'
    has_value: bool
    value_start: int     # valid only if has_value
    value_end: int       # valid only if has_value


# ==========================================================================
# Edit buffer
# ==========================================================================
class Rewrite:
    """Collects text edits by byte offset and applies them safely.

    Record as many inserts/replaces as you like, in any order; result()
    applies them from right to left so offsets never shift under you. Edits
    recorded at the same offset keep the order you added them.
    """
    def __init__(self, code: bytes):
        self._code = code
        self._ops = []
        self._seq = 0

    def insert(self, at: int, text: str):
        self._ops.append((at, at, text.encode(), self._seq)); self._seq += 1

    def replace(self, start: int, end: int, text: str):
        self._ops.append((start, end, text.encode(), self._seq)); self._seq += 1

    def result(self) -> bytes:
        out = self._code
        for start, end, rep, _ in sorted(
                self._ops, key=lambda o: (o[0], o[1], o[3]), reverse=True):
            out = out[:start] + rep + out[end:]
        return out


# ==========================================================================
# Internal AST helpers (students do not need to read past here)
# ==========================================================================
def _walk(node):
    yield node
    for c in node.children:
        yield from c and _walk(c)


def _text(code, node):
    return code[node.start_byte:node.end_byte].decode(errors="replace")


def _core_identifier(node):
    """Descend a declarator chain to the name it declares; return that node."""
    n = node
    while n is not None and n.type not in ("identifier", "type_identifier"):
        nxt = n.child_by_field_name("declarator")
        if nxt is None:
            inner = [c for c in n.children
                     if c.type.endswith("declarator") or c.type == "identifier"]
            nxt = inner[0] if inner else None
        n = nxt
    return n


def _declares_function(declarator):
    """True if this declarator declares a function, not a variable.

    Decided by the declarator directly containing the name: a
    function_declarator immediately around the identifier means a function
    (even one returning a function pointer, e.g. int (*f(void))(int)); a
    pointer/array declarator around the identifier means a variable.
    """
    n = declarator
    parent_type = None
    while n is not None and n.type not in ("identifier", "type_identifier"):
        nxt = n.child_by_field_name("declarator")
        if nxt is None:
            inner = [c for c in n.children
                     if c.type.endswith("declarator") or c.type == "identifier"]
            nxt = inner[0] if inner else None
        if nxt is None:
            return False
        parent_type = n.type
        n = nxt
    return parent_type == "function_declarator"


def _func_declarator(defn):
    # The declarator nearest the name describes the actual function's
    # parameters. An outer function_declarator may describe its return type,
    # as in int (*factory(int n))(int).
    ident = _core_identifier(defn.child_by_field_name("declarator"))
    node = ident.parent if ident is not None else None
    while node is not None and node.type != "function_declarator":
        node = node.parent
    return node


# ==========================================================================
# Source: the query surface students use
# ==========================================================================
class Source:
    def __init__(self, code: bytes, known_functions=()):
        self._code = code
        self._root = _PARSER.parse(code).root_node
        self._defined = self._collect_defined()
        self._known_functions = set(known_functions) | self._defined.keys()
        self._scopes = _ScopeTracker(code, self._root)

    # ---- includes -------------------------------------------------------
    def has_include(self, header: str) -> bool:
        for node in _walk(self._root):
            if node.type != "preproc_include":
                continue
            path = node.child_by_field_name("path")
            if path is not None:
                name = _text(self._code, path)
                if name[:1] in ('"', '<') and name[1:-1].rsplit('/', 1)[-1] == header:
                    return True
        return False

    # ---- functions ------------------------------------------------------
    def _collect_defined(self):
        defined = {}
        for n in _walk(self._root):
            if n.type == "function_definition":
                fd = _func_declarator(n)
                if fd is None:
                    continue
                ident = _core_identifier(fd.child_by_field_name("declarator"))
                if ident is not None:
                    defined[_text(self._code, ident)] = n
        return defined

    def functions(self):
        out = []
        for name, n in self._defined.items():
            body = n.child_by_field_name("body")
            if body is None or body.type != "compound_statement":
                continue
            ret_type = n.child_by_field_name("type")
            type_name = _text(self._code, ret_type).strip() if ret_type else ""
            is_void = type_name == "void" or (
                ret_type is not None and
                self._scopes.kind_at(type_name, ret_type.start_byte) == "void_type")
            outer = _func_declarator(n).parent
            while outer is not None and outer.id != n.id:
                if outer.type == "pointer_declarator":
                    is_void = False  # void *f(...) does not return void.
                outer = outer.parent
            stmts = [c for c in body.children
                     if c.is_named and c.type != "comment"]
            last = stmts[-1] if stmts else None
            noreturn = any(child.type == "type_qualifier" and
                           _text(self._code, child) == "_Noreturn"
                           for child in n.children)
            falls = not noreturn and (last is None or last.type != "return_statement")
            out.append(Func(
                name=name,
                body_open=body.start_byte + 1,
                body_close=body.end_byte - 1,
                is_void=is_void,
                is_main=(name == "main"),
                falls_off_end=falls,
            ))
        return out

    def exported_function_names(self):
        """Program functions visible to other input translation units."""
        return {name for name, node in self._defined.items()
                if not any(child.type == "storage_class_specifier" and
                           _text(self._code, child) == "static"
                           for child in node.children)}

    def registration_declarations(self, names):
        """Keep block-only function prototypes visible in the constructor."""
        return [self._scopes.local_prototypes[name] for name in names
                if name not in self._scopes.file_functions and
                name in self._scopes.local_prototypes]

    # ---- calls ----------------------------------------------------------
    def calls(self):
        """Every call in the file, each tagged as direct or indirect.

        A call is indirect when the thing being called is not a plain named
        function: a struct member, a subscript, a dereference, the result of
        another call, or a plain identifier that is a variable/parameter in
        scope (a function pointer) rather than a declared function.
        """
        out = []
        for n in _walk(self._root):
            if n.type != "call_expression":
                continue
            fn = n.child_by_field_name("function")
            if fn is None:
                continue
            if fn.type == "identifier":
                name = _text(self._code, fn)
                indirect = self._scopes.kind_at(name, fn.start_byte) == "variable"
            else:
                indirect = True
            out.append(Call(
                is_indirect=indirect,
                callee_start=fn.start_byte,
                callee_end=fn.end_byte,
                callee_text=_text(self._code, fn),
            ))
        return out

    # ---- returns --------------------------------------------------------
    def returns_in(self, func: Func):
        """Every return statement inside the given function."""
        defn = self._defined[func.name]
        body = defn.child_by_field_name("body")
        out = []

        def rec(n):
            if n.type == "function_definition" and n is not defn:
                return  # do not descend into a nested function
            if n.type == "return_statement":
                value = next((c for c in n.children
                              if c.is_named and c.type != "comment"), None)
                out.append(Return(
                    start=n.start_byte,
                    end=n.end_byte,
                    has_value=value is not None,
                    value_start=value.start_byte if value else -1,
                    value_end=value.end_byte if value else -1,
                ))
            for c in n.children:
                rec(c)

        rec(body)
        return out

    # ---- address-taken analysis ----------------------------------------
    def address_taken_functions(self):
        """Names of program functions whose address escapes in this file.

        A function's address is taken whenever its name appears anywhere
        other than as the callee of a direct call: in an assignment, an
        initializer (including a table of function pointers), an argument, a
        return value, or after '&'.
        """
        taken = set()
        for n in _walk(self._root):
            if n.type != "identifier":
                continue
            name = _text(self._code, n)
            if name not in self._known_functions:
                continue
            if n.id in self._scopes.declaration_ids:
                continue
            if self._scopes.kind_at(name, n.start_byte) not in (None, "function"):
                continue
            p = n.parent
            if p is not None and p.type == "call_expression":
                callee = p.child_by_field_name("function")
                # Compare by node id, not `is`: tree-sitter hands back a fresh
                # Python object for the same tree position each time, so `is`
                # would be False even for the very same node.
                if callee is not None and callee.id == n.id:
                    continue  # direct call
            taken.add(name)
        return sorted(taken)


# --------------------------------------------------------------------------
# Scope tracking for the indirect-call decision (internal)
# --------------------------------------------------------------------------
class _ScopeTracker:
    """Resolve ordinary identifiers using lexical depth and declaration points.

    A local binding starts after its declarator and ends with its block (or
    for statement). The innermost binding wins, including block-scope function
    declarations that hide an outer function-pointer variable.
    """
    def __init__(self, code, root):
        self._code = code
        self._bindings = {}
        self.declaration_ids = set()
        self.file_functions = set()
        self.local_prototypes = {}
        # Names inside callback prototypes are declarations, but they are not
        # parameters of the surrounding function and must not leak into it.
        for node in _walk(root):
            if node.type == "parameter_declaration":
                ident = _core_identifier(node.child_by_field_name("declarator"))
                if ident is not None:
                    self.declaration_ids.add(ident.id)
        self._scan(root, root.end_byte, 0)

    def _add(self, declarator, end, depth, kind):
        ident = _core_identifier(declarator)
        if ident is None:
            return
        self.declaration_ids.add(ident.id)
        name = _text(self._code, ident)
        self._bindings.setdefault(name, []).append(
            (declarator.end_byte, end, depth, kind))

    def _scan(self, node, end, depth):
        if node.type == "function_definition":
            declarator = node.child_by_field_name("declarator")
            self._add(declarator, end, depth, "function")
            if depth == 0:
                self.file_functions.add(_text(self._code, _core_identifier(declarator)))
            body = node.child_by_field_name("body")
            parameters = _func_declarator(node).child_by_field_name("parameters")
            if parameters is not None:
                for parameter in parameters.named_children:
                    if parameter.type == "parameter_declaration":
                        self._add(parameter.child_by_field_name("declarator"),
                                  body.end_byte, depth + 1, "variable")
            self._scan(body, body.end_byte, depth + 1)
            return
        if node.type in ("compound_statement", "for_statement"):
            end, depth = node.end_byte, depth + 1
        if node.type in ("declaration", "type_definition"):
            type_node = node.child_by_field_name("type")
            type_name = _text(self._code, type_node) if type_node else ""
            type_kind = self.kind_at(type_name, node.start_byte)
            declarators = node.children_by_field_name("declarator")
            for declarator in declarators:
                if declarator.type == "init_declarator":
                    declarator = declarator.child_by_field_name("declarator")
                bare_name = declarator.type in ("identifier", "type_identifier")
                function = _declares_function(declarator) or (
                    bare_name and type_kind == "function_type")
                if node.type == "type_definition":
                    if function:
                        kind = "function_type"
                    elif bare_name and (type_name == "void" or type_kind == "void_type"):
                        kind = "void_type"
                    else:
                        kind = "object_type"
                else:
                    kind = "function" if function else "variable"
                self._add(declarator, end, depth, kind)
                if kind == "function":
                    name = _text(self._code, _core_identifier(declarator))
                    if depth == 0:
                        self.file_functions.add(name)
                    else:
                        prefix = self._code[node.start_byte:declarators[0].start_byte]
                        prototype = (prefix + declarator.text + b";").decode().strip()
                        self.local_prototypes.setdefault(name, prototype)
        elif node.type == "enumerator":
            self._add(node.child_by_field_name("name"), end, depth, "other")
        for child in node.named_children:
            self._scan(child, end, depth)

    def kind_at(self, name, offset):
        visible = [(depth, lo, kind) for lo, hi, depth, kind
                   in self._bindings.get(name, ()) if lo <= offset < hi]
        return max(visible)[2] if visible else None
