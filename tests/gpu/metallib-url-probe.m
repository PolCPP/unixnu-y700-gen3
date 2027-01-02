// SPDX-License-Identifier: GPL-2.0-or-later
// Native regression: compile yourself with the macOS SDK; no pipeline or dispatch.
// All file URLs and scheme-less paths refer to fixtures in a private directory.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>

static int check(id<MTLDevice> d, NSString *label, NSURL *u, BOOL success) {
    NSError *e=nil; id<MTLLibrary> l=[d newLibraryWithURL:u error:&e];
    BOOL ok=success ? (l && [l.functionNames containsObject:@"fma_only"]) : (!l && e!=nil);
    printf("%s library=%d expected=%d result=%d errorCode=%ld\n",
           label.UTF8String,l!=nil,success,ok,(long)e.code);
    return !ok;
}

static NSString *encodedPath(NSString *path) {
    NSMutableCharacterSet *allowed=[[NSCharacterSet URLPathAllowedCharacterSet] mutableCopy];
    [allowed removeCharactersInString:@"?#%"];
    return [path stringByAddingPercentEncodingWithAllowedCharacters:allowed];
}

int main(int argc,const char **argv) {@autoreleasepool {
    if(argc!=2)return 2;
    NSFileManager *fm=[NSFileManager defaultManager];
    NSString *cwd=fm.currentDirectoryPath;
    NSString *source=[NSString stringWithUTF8String:argv[1]];
    if(!source.isAbsolutePath)source=[cwd stringByAppendingPathComponent:source];
    source=[source stringByStandardizingPath];
    if(![NSData dataWithContentsOfFile:source].length)return 3;
    id<MTLDevice> d=MTLCreateSystemDefaultDevice();if(!d)return 4;
    NSString *dir=[NSTemporaryDirectory() stringByAppendingPathComponent:[NSUUID UUID].UUIDString];
    NSError *e=nil;
    if(![fm createDirectoryAtPath:dir withIntermediateDirectories:NO attributes:nil error:&e])return 5;
    NSString *path=[dir stringByAppendingPathComponent:@"fixture.metallib"];
    NSString *space=[dir stringByAppendingPathComponent:@"fixture space.metallib"];
    int bad=0;
    if(![fm copyItemAtPath:source toPath:path error:&e] ||
       ![fm copyItemAtPath:source toPath:space error:&e] ||
       ![fm changeCurrentDirectoryPath:dir]) {
        bad=6;
    } else {
        NSURL *file=[NSURL fileURLWithPath:path];
        NSString *rawPath=encodedPath(path),*spacePath=encodedPath(space);
        NSURL *raw=[NSURL URLWithString:rawPath],*spaced=[NSURL URLWithString:spacePath];
        NSURL *query=[NSURL URLWithString:[rawPath stringByAppendingString:@"?q=1"]];
        NSURL *fragment=[NSURL URLWithString:[rawPath stringByAppendingString:@"#f"]];
        NSURL *relative=[NSURL URLWithString:@"fixture.metallib"];
        if(!raw || raw.scheme || raw.isFileURL || ![raw.path isEqualToString:path] ||
           !spaced || ![spaced.path isEqualToString:space] || ![spacePath containsString:@"%20"] ||
           ![query.path isEqualToString:path] || ![fragment.path isEqualToString:path] ||
           ![relative.path isEqualToString:@"fixture.metallib"]) {
            bad=7;
        } else {
            bad+=check(d,@"file",file,YES);
            bad+=check(d,@"scheme-less-absolute",raw,YES);
            bad+=check(d,@"percent-20",spaced,YES);
            bad+=check(d,@"query",query,YES);
            bad+=check(d,@"fragment",fragment,YES);
            bad+=check(d,@"relative-existing",relative,YES);
            bad+=check(d,@"empty",[NSURL URLWithString:@""],NO);
            bad+=check(d,@"missing-file",[NSURL fileURLWithPath:[dir stringByAppendingPathComponent:@"absent.metallib"]],NO);
            bad+=check(d,@"missing-scheme-less",[NSURL URLWithString:@"absent.metallib"],NO);
            // Apple's driver asserts on nil; test the safer error only on NativeMetal.
            if([d.name containsString:@"NativeMetal"])
                bad+=check(d,@"nil",nil,NO);
            else printf("nil skipped on Apple Metal (asserts)\n");
        }
    }
    if(![fm changeCurrentDirectoryPath:cwd])bad=8;
    if(![fm removeItemAtPath:dir error:&e])bad=9;
    return !!bad;
}}
