
BEGIN {
    FS = ","
}

NR == 1 { next }

{
    key = $1 SUBSEP $2 SUBSEP $3

    count[key]++
    values[key, count[key]] = $5

    if (!(key in seen)) {
        seen[key] = 1
        groups[++ng] = key
    }

    if (!($1 in prog_seen)) {
        prog_seen[$1] = 1
        programs[++np] = $1
    }
}

END {
    # Calculate medians for every group
    for (g = 1; g <= ng; g++) {
        k = groups[g]

        delete sorted

        for (j = 1; j <= count[k]; j++)
            sorted[j] = values[k, j]

        # Insertion sort
        for (j = 2; j <= count[k]; j++) {
            temp = sorted[j]
            p = j - 1

            while (p >= 1 && sorted[p] > temp) {
                sorted[p + 1] = sorted[p]
                p--
            }

            sorted[p + 1] = temp
        }

        # Median calculation
        c = count[k]

        if (c % 2 == 1)
            median[k] = sorted[(c + 1) / 2]
        else
            median[k] = (sorted[c / 2] + sorted[c / 2 + 1]) / 2
    }

    # Puts a markdown table
    for (i = 1; i <= np; i++) {
        p = programs[i]

        printf "\n---\n\n"
        printf "**`%s.c` benchmarking report table**\n\n", p

        print "| Configuration | `-O0` median (s) | `-O0` overhead | `-O2` median (s) | `-O2` overhead |"
        print "| :-----------: | :--------------: | :------------: | :-------------: | :------------: |"

        base0 = p SUBSEP "O0" SUBSEP "none"
        base2 = p SUBSEP "O2" SUBSEP "none"

        cfg_names[1] = "None"
        cfg_names[2] = "Forward edge"
        cfg_names[3] = "Backward edge"
        cfg_names[4] = "Both"

        cfg_ids[1] = "none"
        cfg_ids[2] = "fwd"
        cfg_ids[3] = "bwd"
        cfg_ids[4] = "both"

        for (j = 1; j <= 4; j++) {
            cfg = cfg_ids[j]

            k0 = p SUBSEP "O0" SUBSEP cfg
            k2 = p SUBSEP "O2" SUBSEP cfg

            # Median values
            s0 = (k0 in median) ? sprintf("%.6f", median[k0]) : ""
            s2 = (k2 in median) ? sprintf("%.6f", median[k2]) : ""

            # Overhead calculation
            if (j == 1) {
                o0 = "---"
                o2 = "---"
            } else {
                o0 = (k0 in median && base0 in median) \
                    ? sprintf("~%.0f%%", (median[k0] / median[base0] - 1) * 100) : ""

                o2 = (k2 in median && base2 in median) \
                    ? sprintf("~%.0f%%", (median[k2] / median[base2] - 1) * 100) : ""
            }

            printf "| %-13s | %16s | %14s | %15s | %14s |\n", \
                cfg_names[j], s0, o0, s2, o2
        }
    }
}
