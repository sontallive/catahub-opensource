"""Deterministic, fail-closed source transforms for the native touch adapter.

These recipes operate on text read from a temporary Git index, after pinned
platform patches. They never edit the clean checkout or use fuzzy patching.
"""
import difflib
import re

RECIPE = 'native-touch-input-v2'
FILES = ('src/game.cpp', 'src/handle_action.cpp', 'src/sdltiles.cpp', 'src/debug.cpp',
         'src/input.cpp', 'src/input.h', 'src/bionics.cpp', 'src/mutation_ui.cpp', 'src/npctalk.cpp')
OPTIONAL_FILES = ('src/input_context.h', 'src/uilist.cpp')
CAPABILITY_HEADER = 'src/cata_touch_input.h'
CAPABILITY_SOURCE = '''#pragma once

// Shared input metadata; native UI, JNI and host hooks keep platform guards.
#if defined(__ANDROID__) || defined(CATA_IOS)
#ifndef CATA_TOUCH_INPUT
#define CATA_TOUCH_INPUT 1
#endif
#endif
'''

class StructureMismatch(ValueError):
    pass


def replace_once(source, pattern, replacement, description):
    matches = list(re.finditer(pattern, source, re.MULTILINE))
    if len(matches) != 1:
        raise StructureMismatch(f'{description}: expected one compatible source location, found {len(matches)}')
    match = matches[0]
    value = replacement(match) if callable(replacement) else match.expand(replacement)
    return source[:match.start()] + value + source[match.end():]


def function_span(source, signature):
    """Find one function and balance braces while skipping C++ strings/comments."""
    matches = list(re.finditer(signature, source, re.MULTILINE))
    if len(matches) != 1:
        raise StructureMismatch(f'{signature}: expected one function, found {len(matches)}')
    start = matches[0].start()
    opening = source.find('{', matches[0].end())
    if opening < 0:
        raise StructureMismatch(f'{signature}: function body missing')
    tokens = re.finditer(r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|[{}]', source[opening:])
    depth = 0
    for token in tokens:
        if token.group() == '{': depth += 1
        elif token.group() == '}':
            depth -= 1
            if depth == 0: return start, opening + token.end()
    raise StructureMismatch(f'{signature}: unbalanced function body')


def include_hooks(source):
    if '#include "cata_ios_hooks.h"' in source: return source
    return '#if defined(CATA_IOS)\n#include "cata_ios_hooks.h"\n#endif\n' + source


def transform_sources(sources):
    """One shared recipe, selected by capabilities, not CDDA version strings."""
    missing = set(FILES) - sources.keys()
    if missing: raise StructureMismatch(f'Missing upstream source files: {sorted(missing)}')
    result = dict(sources)
    game = include_hooks(sources['src/game.cpp'])
    if 'cata_ios_learn_inventory(' not in game:
        game = replace_once(game, r'^(?P<indent>[ \t]*)item\s*&\s*oThisItem\s*=\s*\*locThisItem\s*;',
            lambda m: m.group() + '\n#if defined(CATA_IOS)\n' + m['indent'] +
            'if( u.has_item( oThisItem ) ) cata_ios_learn_inventory( oThisItem.invlet, oThisItem.tname() );\n#endif',
            'game.cpp inventory item menu')
    start, end = function_span(game, r'^bool\s+game::save\s*\(\s*\)')
    save = game[start:end]
    if 'cata_ios_checkpoint();' not in save:
        save = replace_once(save, r'^(?P<indent>[ \t]*)return\s+true\s*;',
            lambda m: '#if defined(CATA_IOS)\n' + m['indent'] + 'cata_ios_checkpoint();\n#endif\n' + m.group(),
            'game.cpp successful save return')
        game = game[:start] + save + game[end:]
    result['src/game.cpp'] = game

    actions = include_hooks(sources['src/handle_action.cpp'])
    if 'cata_ios_learn_action(' not in actions:
        actions = replace_once(actions,
            r'add_best_key_for_action_to_quick_shortcuts\s*\(\s*act\s*,\s*ctxt\.get_category\s*\(\s*\)\s*,\s*false\s*\)\s*;\s*\}\s*\n[ \t]*#endif',
            lambda m: m.group() + '\n#if defined(CATA_IOS)\n' +
            '            if( ctxt.get_category() == "DEFAULTMODE" ) cata_ios_learn_action( static_cast<int>( act ) );\n#endif',
            'handle_action.cpp Android action-menu selection')
    result['src/handle_action.cpp'] = actions

    sdl = sources['src/sdltiles.cpp']
    if 'cata_ios_observe_input( last_input );' not in sdl:
        sdl = replace_once(sdl, r'^(?P<indent>[ \t]*)if[^\n]*cata_ios_take_input\s*\(\s*last_input\s*\)[^\n]*$',
            lambda m: m['indent'] + 'cata_ios_observe_input( last_input );\n' + m.group(),
            'sdltiles.cpp native input polling')
    result['src/sdltiles.cpp'] = sdl

    input_source = sources['src/input.cpp']
    start, end = function_span(input_source, r'^void\s+input_manager::wait_for_any_key\s*\(\s*\)')
    wait = input_source[start:end]
    if 'cata_ios_input_scope' not in wait:
        wait = replace_once(wait, r'^[ \t]*input_context\s+ctxt\s*\(\s*"WAIT_FOR_ANY_KEY"[^\n]*;',
            lambda m: m.group() + '\n#if defined(CATA_IOS)\n    const cata_ios_input_scope ios_context(ctxt);\n#endif',
            'input.cpp raw wait input scope')
        input_source = input_source[:start] + wait + input_source[end:]
    result['src/input.cpp'] = input_source

    debug = sources['src/debug.cpp']
    if 'const cata_ios_input_scope ios_context(ctxt);' not in debug:
        debug = include_hooks(debug)
        debug = replace_once(debug,
            r'#if defined\(__ANDROID__\)(?=\n[ \t]*input_context\s+ctxt\s*\(\s*"DEBUG_MSG")',
            '#if defined(__ANDROID__) || defined(CATA_IOS)', 'debug.cpp native debug input context')
        debug = replace_once(debug, r"(?P<line>^[ \t]*ctxt\.register_manual_key\s*\(\s*' '\s*\)\s*;)\n#endif",
            lambda m: m.group('line') + '\n#if defined(CATA_IOS)\n    const cata_ios_input_scope ios_context(ctxt);\n#endif\n#endif',
            'debug.cpp raw debug input scope')
    result['src/debug.cpp'] = debug
    # Only the metadata guards explicitly shared by reviewed baseline patches
    # are normalized. Never broaden an upstream Android-only branch.
    shared_guard = '#if defined(__ANDROID__) || defined(CATA_IOS)'
    for name in FILES + OPTIONAL_FILES:
        if name not in result:
            continue
        source = result[name]
        if re.search(r'^' + re.escape(shared_guard) + r'$', source, re.MULTILINE):
            source = re.sub(r'^' + re.escape(shared_guard) + r'$', '#if defined(CATA_TOUCH_INPUT)', source, flags=re.MULTILINE)
            if '#include "cata_touch_input.h"' not in source:
                source = '#include "cata_touch_input.h"\n' + source
        result[name] = source
    existing = result.get(CAPABILITY_HEADER)
    if existing is not None and existing != CAPABILITY_SOURCE:
        raise StructureMismatch('Conflicting upstream touch capability header; review the adapter')
    result[CAPABILITY_HEADER] = CAPABILITY_SOURCE
    # Existing markers are accepted only when there is exactly one executable
    # hook. Comments or duplicate pre-existing instrumentation cannot silently
    # turn a required transform into a no-op.
    non_code = r'//[^\n]*|/\*[\s\S]*?\*/|"(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\''
    for filename, symbol in [('src/game.cpp', 'cata_ios_learn_inventory'),
                             ('src/game.cpp', 'cata_ios_checkpoint'),
                             ('src/handle_action.cpp', 'cata_ios_learn_action'),
                             ('src/sdltiles.cpp', 'cata_ios_observe_input')]:
        code = re.sub(non_code, '', result[filename])
        count = len(re.findall(r'\b' + symbol + r'\s*\(', code))
        if count != 1:
            raise StructureMismatch(f'{filename}: expected one executable {symbol} hook, found {count}')
    return result


def generate_patch(sources):
    transformed = transform_sources(sources)
    lines = []
    for name in sorted(transformed):
        lines.extend(difflib.unified_diff(sources.get(name, '').splitlines(True), transformed[name].splitlines(True),
                                        fromfile='a/' + name if name in sources else '/dev/null', tofile='b/' + name))
    return ''.join(lines).encode()
