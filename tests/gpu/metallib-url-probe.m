// SPDX-License-Identifier: GPL-2.0-or-later
// Native regression: compile yourself with the macOS SDK; no pipeline or dispatch.
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
static int check(id<MTLDevice> d, NSString *label, NSURL *u, BOOL success) {
    NSError *e=nil; id<MTLLibrary> l=[d newLibraryWithURL:u error:&e];
    BOOL ok=success ? (l && [l.functionNames containsObject:@"fma_only"]) : !l;
    printf("%s library=%d expected=%d result=%d errorCode=%ld\n",
           label.UTF8String,l!=nil,success,ok,(long)e.code);
    return !ok;
}
int main(int argc,const char **argv) {@autoreleasepool {
    if(argc!=2)return 2;
    NSString *path=[[NSString stringWithUTF8String:argv[1]] stringByStandardizingPath];
    NSURL *file=[NSURL fileURLWithPath:path],*raw=[NSURL URLWithString:path];
    if(![path isAbsolutePath] || !raw || raw.host || raw.scheme || raw.baseURL ||
       raw.query || raw.fragment || raw.isFileURL || ![raw.path isEqualToString:path])return 3;
    NSData *bytes=[NSData dataWithContentsOfURL:file]; if(!bytes.length)return 4;
    id<MTLDevice> d=MTLCreateSystemDefaultDevice();if(!d)return 5;
    int bad=check(d,@"file",file,YES)+check(d,@"scheme-less",raw,YES);
    bad+=check(d,@"nil",nil,NO)+check(d,@"empty",[NSURL URLWithString:@""],NO);
    NSString *missing=[path stringByAppendingString:@".absent"];
    if([[NSFileManager defaultManager] fileExistsAtPath:missing])return 6;
    bad+=check(d,@"missing",[NSURL fileURLWithPath:missing],NO);
    bad+=check(d,@"relative",[NSURL URLWithString:@"relative-no-real-fixture.metallib"],NO);
    bad+=check(d,@"query",[NSURL URLWithString:[path stringByAppendingString:@"?q=1"]],NO);
    bad+=check(d,@"fragment",[NSURL URLWithString:[path stringByAppendingString:@"#f"]],NO);
    return !!bad;
}}
