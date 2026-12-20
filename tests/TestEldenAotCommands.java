// SPDX-License-Identifier: GPL-2.0-or-later
package dev.unchartedg2.game;

import java.nio.file.Path;
import java.util.*;

public class TestEldenAotCommands {
    private static void option(List<String> args,String key,Path expected){
        int index=args.indexOf(key);
        if(index<0 || index!=args.lastIndexOf(key) || !args.get(index+1).equals(expected.toString()))
            throw new AssertionError(key+" in "+args);
    }
    private static void forbid(List<String> args,String... keys){
        for(String key:keys)if(args.contains(key))throw new AssertionError(key+" in "+args);
    }
    public static void main(String[] args){
        String valid = "ER memory tso=0 ordered=0/0 ordinary=123/456";
        if (!valid.equals(AotCommand.memoryProfile("report\n"+valid+"\r\nend"))) throw new AssertionError(valid);
        for (String bad : List.of("", "no traps", valid.replace("tso=0","tso=1"),
                valid.replace("0/0","1/0"), valid.replace("0/0","0/1"),
                valid.replace("123","0"), valid+"\n"+valid, valid+"\nER memory tso=1"))
            if (AotCommand.memoryProfile(bad)!=null) throw new AssertionError(bad);
        Path game=Path.of("/storage/emulated/0/CUSA18723"),root=Path.of("/private/cache with spaces");
        for(boolean optimized:new boolean[]{false,true}){
            Path work=AotCommand.directory(root,optimized);
            if(!work.equals(optimized?root:root.resolve("o1")))throw new AssertionError(work);
            for(int level=0;level<=2;level++){
                String summary="== compile summary (aarch64, -O"+level+", 256 shards, 6 threads) ==";
                if(AotCommand.matchesProfile(work,summary)!=(level==(optimized?2:1)))
                    throw new AssertionError("Wrong cache profile: "+summary);
            }
            AotCommand command=new AotCommand(Path.of("/lib/libbbrecomp.so"),game,work,List.of("0x10","0x1000"),optimized);
            List<String> probe=command.inspect(),build=command.compile();
            for(List<String> call:List.of(probe,build)){
                option(call,"--boot",work.resolve("boot-linked.bin"));
                option(call,"--extra-entries",work.resolve("required-entries.txt"));
                if(!call.containsAll(List.of("--check-entries","0x10,0x1000","--target","aarch64",
                        "--resume-entries",optimized?"-O2":"-O1")))throw new AssertionError(call);
                forbid(call,"--tso","-O0",optimized?"-O1":"-O2");
                if(optimized&&!call.containsAll(List.of("--jobs","2","--shards","64")))throw new AssertionError(call);
                if(!optimized){
                    forbid(call,"--jobs");
                    if(!"256".equals(call.get(call.indexOf("--shards")+1)))throw new AssertionError(call);
                }
            }
            // The 0.1.5 command requested library verification before generation.
            forbid(probe,"--so","--json","--game-dir","--bundle-dir","--stats","--resume",
                   work.resolve("libeldenaot.so").toString());
            if(!probe.contains("--units-only"))throw new AssertionError(probe);
            option(probe,"--elf",game.resolve("eboot.bin"));
            option(probe,"--prx-dir",game.resolve("sce_module"));
            option(probe,"--dump-units",work.resolve("preflight-units.txt"));
            forbid(build,"--units-only","--elf","--prx-dir");
            option(build,"--game-dir",game);
            option(build,"--so",work.resolve("libeldenaot.so"));
            option(build,"--json",work.resolve("libeldenaot.json"));
            option(build,"--stats",work.resolve("compile.txt"));
            option(build,"--bundle-dir",work.resolve("bundle"));
            option(build,"--dump-units",work.resolve("unit-map.txt"));
            if(!build.contains("--resume")||!probe.equals(command.inspect()))throw new AssertionError(build);
        }
        System.out.println("PASS isolated ARM64 input checks and library generation, O1 and O2");
    }
}
