/*
 * Windows 剪贴板访问、格式转换和读取位图前的容量检查。
 * SPDX-FileCopyrightText: (C) 2025 Deskflow Developers
 * SPDX-FileCopyrightText: (C) 2012 - 2016 Synergy App Ltd
 * SPDX-FileCopyrightText: (C) 2002 Chris Schoeneman
 * SPDX-License-Identifier: GPL-2.0-only WITH LicenseRef-OpenSSL-Exception
 */

#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include "deskflow/IClipboard.h"

class IMSWindowsClipboardConverter;
class IMSWindowsClipboardFacade;
class IEventQueue;
class EventQueueTimer;

//! Microsoft windows clipboard implementation
class MSWindowsClipboard : public IClipboard
{
public:
  /// 为窗口 window 创建剪贴板，仅读取源可传入位图字节上限。无返回值，内存不足可抛出 std::bad_alloc。
  explicit MSWindowsClipboard(HWND window, std::optional<uint64_t> bitmapReadLimit = std::nullopt);
  /// 为 window 注入借用的系统接口 facade。无返回值，创建转换器时可能抛出 std::bad_alloc。
  MSWindowsClipboard(HWND window, IMSWindowsClipboardFacade &facade);
  ~MSWindowsClipboard() override;

  /// 提交 source 快照，可传入远端认领时的 grabSequence。写入或由 events 安排重试成功返回 true，分配失败可抛出 std::bad_alloc。
  bool submit(const IClipboard &source, IEventQueue &events, std::optional<DWORD> grabSequence = std::nullopt);
  /// 撤销旧任务并释放未交付的句柄。无参数和返回值，事件队列加锁失败可抛出 std::system_error。
  void cancelWrite();

  //! Empty clipboard without ownership
  /*!
  Take ownership of the clipboard and clear all data from it.
  This must be called between a successful open() and close().
  Return false if the clipboard ownership could not be taken;
  the clipboard should not be emptied in this case.  Unlike
  empty(), isOwnedByDeskflow() will return false when emptied
  this way.  This is useful when deskflow wants to put data on
  clipboard but pretend (to itself) that some other app did it.
  When using empty(), deskflow assumes the data came from the
  server and doesn't need to be sent back.  emptyUnowned()
  makes deskflow send the data to the server.
  */
  bool emptyUnowned();

  //! Test if clipboard is owned by deskflow
  static bool isOwnedByDeskflow();

  /// 检查 DIB 内存句柄 bitmap 的分配大小是否在 maxBytes 之内，无效句柄返回 false，不抛出业务异常。
  static bool isBitmapWithinLimit(HGLOBAL bitmap, uint64_t maxBytes);

  // IClipboard overrides
  bool empty() override;
  void add(Format, const std::string &data) override;
  bool open(Time) const override;
  void close() const override;
  Time getTime() const override;
  bool has(Format) const override;
  std::string get(Format) const override;

  void setFacade(IMSWindowsClipboardFacade &facade);

private:
  /// 尝试提交已转换的内容。无参数，完成或已安排重试返回 true，分配失败可抛出 std::bad_alloc。
  bool tryWrite();
  /// 移除已触发或取消的单次定时器。无参数和返回值，加锁失败可抛出 std::system_error。
  void stopRetry();
  void clearConverters();

  UINT convertFormatToWin32(Format) const;
  HANDLE convertTextToWin32(const std::string &data) const;
  std::string convertTextFromWin32(HANDLE) const;

  static UINT getOwnershipFormat();

private:
  using ConverterList = std::vector<IMSWindowsClipboardConverter *>;

  HWND m_window;
  const std::optional<uint64_t> m_bitmapReadLimit;
  mutable bool m_skipBitmap = false;
  mutable std::mutex m_mutex;
  mutable Time m_time;
  ConverterList m_converters;
  static UINT s_ownershipFormat;
  IMSWindowsClipboardFacade *m_facade;
  bool m_deleteFacade;

  // 仅持有最新一次投递的转换结果，重试期间不引用源剪贴板。
  using Buffer = std::unique_ptr<void, decltype(&GlobalFree)>;
  std::vector<std::pair<UINT, Buffer>> m_pending;
  IEventQueue *m_events = nullptr;
  EventQueueTimer *m_retryTimer = nullptr;
  uint64_t m_generation = 0;
  DWORD m_expectedSequence = 0;
  std::size_t m_retry = 0;
};

//! Clipboard format converter interface
/*!
This interface defines the methods common to all win32 clipboard format
converters.
*/
class IMSWindowsClipboardConverter
{
public:
  virtual ~IMSWindowsClipboardConverter() = default;
  // accessors

  // return the clipboard format this object converts from/to
  virtual IClipboard::Format getFormat() const = 0;

  // return the atom representing the win32 clipboard format that
  // this object converts from/to
  virtual UINT getWin32Format() const = 0;

  // convert from the IClipboard format to the win32 clipboard format.
  // the input data must be in the IClipboard format returned by
  // getFormat().  the return data will be in the win32 clipboard
  // format returned by getWin32Format(), allocated by GlobalAlloc().
  virtual HANDLE fromIClipboard(const std::string &) const = 0;

  // convert from the win32 clipboard format to the IClipboard format
  // (i.e., the reverse of fromIClipboard()).
  virtual std::string toIClipboard(HANDLE data) const = 0;
};
