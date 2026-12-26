// fbunstick - a fastboot whose download broke off waits for the missing bytes: send zeros until it answers. They stay in its memory; nothing is booted or written.
#import <Foundation/Foundation.h>
#import <IOUSBHost/IOUSBHost.h>
int main(void) { @autoreleasepool {
  NSMutableDictionary *m = (__bridge_transfer NSMutableDictionary *)IOServiceMatching("IOUSBHostInterface");
  io_iterator_t it = 0; IOServiceGetMatchingServices(kIOMainPortDefault, (__bridge_retained CFDictionaryRef)m, &it);
  io_service_t s, found = 0;
  while ((s = IOIteratorNext(it))) {
    NSNumber *c = (__bridge_transfer NSNumber *)IORegistryEntryCreateCFProperty(s, CFSTR("bInterfaceClass"), 0, 0), *b = (__bridge_transfer NSNumber *)IORegistryEntryCreateCFProperty(s, CFSTR("bInterfaceSubClass"), 0, 0), *p = (__bridge_transfer NSNumber *)IORegistryEntryCreateCFProperty(s, CFSTR("bInterfaceProtocol"), 0, 0);
    if (c.intValue == 255 && b.intValue == 66 && p.intValue == 3) { found = s; break; }
  }
  if (!found) { puts("no fastboot"); return 1; }
  NSError *e = nil; IOUSBHostInterface *i = [[IOUSBHostInterface alloc] initWithIOService:found options:0 queue:nil error:&e interestHandler:nil];
  if (!i) { NSLog(@"open: %@", e); return 1; }
  const IOUSBConfigurationDescriptor *cd = i.configurationDescriptor; const IOUSBDescriptorHeader *h = NULL; int in = 0, out = 0;
  while ((h = IOUSBGetNextDescriptor(cd, h))) if (h->bDescriptorType == 5) { int a = ((const IOUSBEndpointDescriptor *)h)->bEndpointAddress; if (a & 128) in = a; else out = a; }
  IOUSBHostPipe *pi = [i copyPipeWithAddress:in error:&e], *po = [i copyPipeWithAddress:out error:&e];
  if (!pi || !po) { NSLog(@"pipes: %@", e); return 1; }
  __block int answers = 0; NSMutableData *r = [NSMutableData dataWithLength:512];
  if (![pi enqueueIORequestWithData:r completionTimeout:0 error:&e completionHandler:^(IOReturn st, NSUInteger n) { printf("answer %x, %lu: %.*s\n", st, (unsigned long)n, (int)n, (char *)r.bytes); answers = 1; }]) { NSLog(@"read: %@", e); return 1; }
  NSMutableData *z = [NSMutableData dataWithLength:16384]; NSUInteger total = 0, n = 0;
  while (!answers && total < 110u << 20) { if (![po sendIORequestWithData:z bytesTransferred:&n completionTimeout:3 error:&e]) { NSLog(@"after %lu: %@", (unsigned long)total, e); break; } total += n; }
  usleep(300000); printf("sent %lu bytes, answered %d\n", (unsigned long)total, answers);
  [pi abortWithError:nil]; [i destroy];
} return 0; }
