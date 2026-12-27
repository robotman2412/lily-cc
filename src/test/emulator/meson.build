test_cases = [
    'abi-clobber',
    # 'abi-return',
    'empty',
    'control-flow',
    'crc32',
    'doubly-linked-list',
    'int-unary',
    'int-arithmetic',
    'large-aggregate',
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
        if case_name == 'abi-return'
            driver = custom_target(
                'riscv-abi-return',
                input: [assembly, 'abi-return-driver.c'],
                output: 'abi-return.elf',
                command: [riscv_gcc, '-O2', '-static', '@INPUT@', '-o', '@OUTPUT@'],
            )
            foreach scenario : ['narrow', 'wide']
                test('riscv-abi-return-' + scenario, qemu_riscv, suite: 'emulator', args: [driver, scenario])
            endforeach
            continue
        endif
        if case_name == 'abi-clobber'
            foreach reg : ['ra', 't0']
                name = 'riscv-abi-clobber-' + reg
                driver = custom_target(
                    name,
                    input: [assembly, 'abi-clobber-driver.c'],
                    output: name + '.elf',
                    command: [riscv_gcc, '-static', '-DJUMP_REG="' + reg + '"', '@INPUT@', '-o', '@OUTPUT@'],
                )
                foreach scenario : ['scalar', 'pointer', 'expression', 'arguments', 'ten-arguments', 'repeated', 'by-value', 'hidden-return']
                    test(name + '-' + scenario, qemu_riscv, suite: 'emulator', args: [driver, scenario])
                endforeach
            endforeach
            continue
        endif
        program = custom_target(
            'riscv-' + case_name + '-elf',
            input: [assembly, polyfill],
            output: case_name + '.elf',
            command: [riscv_gcc, '-static', '@INPUT@', '-o', '@OUTPUT@'],
        )
        test('riscv-' + case_name, qemu_riscv, suite: 'emulator', args: [program])
    endforeach
endif
