// SPDX-License-Identifier: GPL-2.0-or-later
package dev.unchartedg2.game;

import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

/** Keep discovery independent of the shared library and its metadata. */
final class AotCommand {
    private final List<String> common;
    private final Path game, work;

    // Keep prior O2 objects resumable. Never load a legacy fast (-O0) library as O1.
    static Path directory(Path root, boolean useO2) {
        return useO2 ? root : root.resolve("o1");
    }

    static String level(boolean useO2) { return useO2 ? "-O2" : "-O1"; }

    static String memoryProfile(String stats) {
        String result = null;
        for (String line : stats.split("\n")) {
            line = line.trim();
            if (!line.startsWith("ER memory")) continue;
            if (result!=null || !line.matches("ER memory tso=0 ordered=0/0 ordinary=[1-9][0-9]*/[1-9][0-9]*"))
                return null;
            result=line;
        }
        return result;
    }

    static boolean matchesProfile(Path work, String stats) {
        boolean useO2 = !"o1".equals(work.getFileName().toString());
        return stats.contains("compile summary (aarch64, "+level(useO2)+",");
    }

    AotCommand(Path compiler, Path game, Path work, List<String> pcs, boolean useO2) {
        this.game=game.toAbsolutePath();
        this.work=work;
        common=new ArrayList<>(Arrays.asList(compiler.toString(),
            "--boot",work.resolve("boot-linked.bin").toString(),
            "--extra-entries",work.resolve("required-entries.txt").toString(),
            "--check-entries",String.join(",",pcs),
            "--target","aarch64","--host","armv8.2","--resume-entries",
            "--no-callee-saved","--no-nice","--progress"));
        common.add(level(useO2));
        if(useO2)common.addAll(Arrays.asList("--jobs","2","--shards","64"));
        // Isolate large switches, leave the worker count to the memory planner.
        else common.addAll(Arrays.asList("--shards","256"));
    }

    List<String> inspect() {
        List<String> cmd=new ArrayList<>(common);
        cmd.addAll(Arrays.asList("--elf",game.resolve("eboot.bin").toString(),
            "--prx-dir",game.resolve("sce_module").toString(),
            "--dump-units",work.resolve("preflight-units.txt").toString(),"--units-only"));
        return cmd;
    }

    List<String> compile() {
        List<String> cmd=new ArrayList<>(common);
        cmd.addAll(Arrays.asList("--game-dir",game.toString(),
            "--so",work.resolve("libeldenaot.so").toString(),
            "--json",work.resolve("libeldenaot.json").toString(),
            "--stats",work.resolve("compile.txt").toString(),
            "--dump-units",work.resolve("unit-map.txt").toString(),
            "--bundle-dir",work.resolve("bundle").toString(),"--resume"));
        return cmd;
    }
}
