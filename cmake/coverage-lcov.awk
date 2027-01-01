/^SF:/ {
    source = substr($0, 4)
    delete excluded
    delete excluded_branch
    in_excl = 0
    in_excl_br = 0
    lineno = 0
    while ((getline src_line < source) > 0) {
        lineno++
        if (index(src_line, "LCOV_EXCL_START") > 0) in_excl = 1
        if (index(src_line, "LCOV_EXCL_BR_START") > 0) in_excl_br = 1
        if (in_excl || index(src_line, "LCOV_EXCL_LINE") > 0) excluded[lineno] = 1
        if (in_excl_br || index(src_line, "LCOV_EXCL_BR_LINE") > 0) excluded_branch[lineno] = 1
        if (index(src_line, "LCOV_EXCL_STOP") > 0) in_excl = 0
        if (index(src_line, "LCOV_EXCL_BR_STOP") > 0) in_excl_br = 0
    }
    close(source)
    print
    next
}
/^DA:|^BRDA:/ {
    split(substr($0, index($0, ":") + 1), fields, ",")
    if (fields[1] in excluded) next
    if (/^BRDA:/ && fields[1] in excluded_branch) next
    print
    next
}
{ print }
