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

    AotCommand(Path compiler, Path game, Path work, List<String> pcs, boolean optimized) {
        this.game=game.toAbsolutePath();
        this.work=work;
        common=new ArrayList<>(Arrays.asList(compiler.toString(),
            "--boot",work.resolve("boot-linked.bin").toString(),
            "--extra-entries",work.resolve("required-entries.txt").toString(),
            "--check-entries",String.join(",",pcs),
            "--target","aarch64","--host","armv8.2","--resume-entries",
            "--no-callee-saved","--no-nice","--progress"));
        if(optimized)common.addAll(Arrays.asList("-O2","--jobs","2","--shards","64"));
        else common.add("-O0");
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
