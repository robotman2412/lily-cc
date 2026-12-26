test_cases = [
    'empty',
    # 'control-flow',
    'crc32',
    'doubly-linked-list',
    'int-unary',
    'int-arithmetic',
    'printing',
    'sort',
    'string-builder',
]

riscv_gcc = find_program('riscv64-linux-gnu-gcc', required: false)
qemu_riscv = find_program('qemu-riscv64', required: false)
if riscv_gcc.found() and qemu_riscv.found()
    polyfill = custom_target(
        'riscv-polyfill',
        input: 'polyfill.c',
        output: 'polyfill.o',
        command: [riscv_gcc, '-c', '@INPUT@', '-o', '@OUTPUT@'],
    )

    common_dir = meson.current_source_dir() / 'common'
    foreach case_name : test_cases
        assembly = custom_target(
            'riscv-' + case_name + '-asm',
            input: 'common/' + case_name + '.c',
            output: case_name + '.S',
            command: [find_program('env'), '-C', common_dir, lilycc_target.full_path(), '@PLAINNAME@'],
            # Compiler implementation changes can rebuild a shared library without relinking lilycc.
            depends: [lilycc_target, front_c_target, back_riscv_target, common_target],
            depend_files: 'common/polyfill.h',
            capture: true,
        )
        program = custom_target(
            'riscv-' + case_name + '-elf',
            input: [assembly, polyfill],
            output: case_name + '.elf',
            command: [riscv_gcc, '-static', '@INPUT@', '-o', '@OUTPUT@'],
        )
        test('riscv-' + case_name, qemu_riscv, args: [program])
    endforeach
endif
