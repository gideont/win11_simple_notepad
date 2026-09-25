BEGIN {
    valid_pattern = "^[0-9]+(\\.[0-9]+)?(\\.[0-9]+)?(\\.[0-9]+)?$"
}

{
    sub(/\r$/, "")
    if (NR != 1 || $0 !~ valid_pattern) {
        print "version.txt must contain one numeric version with one to four components (for example, 1.0.3)." > "/dev/stderr"
        failed = 1
        exit 1
    }

    version = $0
    count = split(version, component, ".")
    for (i = 1; i <= count; ++i) {
        if (component[i] > 65535) {
            print "Each version component must be between 0 and 65535." > "/dev/stderr"
            failed = 1
            exit 1
        }
    }
    for (i = count + 1; i <= 4; ++i) component[i] = 0
    seen = 1
}

END {
    if (failed) exit 1
    if (!seen) {
        print "version.txt is empty." > "/dev/stderr"
        exit 1
    }

    print "#ifndef NEXUSFLOW_GENERATED_VERSION_H" > output
    print "#define NEXUSFLOW_GENERATED_VERSION_H" > output
    print "" > output
    printf "#define NEXUSFLOW_VERSION_TUPLE %d,%d,%d,%d\n", component[1], component[2], component[3], component[4] > output
    printf "#define NEXUSFLOW_VERSION_TEXT \"%s\"\n", version > output
    printf "#define NEXUSFLOW_VERSION_WTEXT L\"%s\"\n", version > output
    printf "#define NEXUSFLOW_VERSION_RC_TEXT \"%s\\0\"\n", version > output
    print "" > output
    print "#endif" > output
    close(output)
}
