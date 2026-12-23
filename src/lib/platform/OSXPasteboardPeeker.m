/*
 * 访问 macOS 通用剪贴板变化计数和拖放文件信息。
 * SPDX-FileCopyrightText: (C) 2013 - 2016 Synergy App Ltd
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#import "platform/OSXPasteboardPeeker.h"

#import <Cocoa/Cocoa.h>
#import <CoreData/CoreData.h>
#import <Foundation/Foundation.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

/// 无参数。返回通用剪贴板变化计数，读取异常时禁用缓存并保留系统内容。
int64_t getGeneralPasteboardChangeCount(void)
{
  @autoreleasepool {
    @try {
      return [[NSPasteboard generalPasteboard] changeCount];
    } @catch (NSException *exception) {
      NSLog(@"读取系统剪贴板变化计数失败，跳过缓存复用：%@", exception.name);
      return 0;
    }
  }
}

CFStringRef getDraggedFileURL()
{
  NSString *pbName = NSDragPboard;
  NSPasteboard *pboard = [NSPasteboard pasteboardWithName:pbName];

  NSMutableString *string;
  string = [[NSMutableString alloc] initWithCapacity:0];

  NSArray *files = [pboard propertyListForType:NSFilenamesPboardType];
  for (id file in files) {
    [string appendString:(NSString *)file];
    [string appendString:@"\0"];
  }

  return (CFStringRef)string;
}
