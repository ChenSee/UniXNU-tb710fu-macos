// SPDX-License-Identifier: BSD-2-Clause-Patent
// TB710FU Apple Account sign-in compatibility for akd on macOS 27.3.
//
// Since 2026-12-25 Apple's GrandSlam endpoint answers SRP init requests that do
// not name the calling app with -20970 before checking the account or password.
// The native macOS 27.3 akd in this system build sends no client app name, so
// both Apple Account sign-in and account creation fail in System Settings and
// the App Store. This dylib is inserted into akd only and adds the app identity
// headers to its Apple authentication requests.
#import <Foundation/Foundation.h>
#import <objc/runtime.h>

static NSString *const kTBClientAppName = @"X-Apple-Client-App-Name";
static NSString *const kTBClientBundleId = @"X-Apple-I-Client-Bundle-Id";
static NSString *const kTBAppInfo = @"X-Apple-App-Info";

static void (*g_set_value)(id, SEL, NSString *, NSString *);
static void (*g_add_value)(id, SEL, NSString *, NSString *);
static void (*g_set_all)(id, SEL, NSDictionary *);

static BOOL tb_is_apple_host(NSURL *url)
{
    NSString *host = url.host.lowercaseString;
    if (host.length == 0) {
        return NO;
    }
    return [host isEqualToString:@"apple.com"] || [host hasSuffix:@".apple.com"];
}

static void tb_set_header(NSMutableURLRequest *request, NSString *value, NSString *field)
{
    if ([request valueForHTTPHeaderField:field].length != 0) {
        return;
    }
    SEL selector = @selector(setValue:forHTTPHeaderField:);
    if (g_set_value != NULL) {
        g_set_value(request, selector, value, field);
    } else {
        [request setValue:value forHTTPHeaderField:field];
    }
}

static void tb_add_identity_headers(NSMutableURLRequest *request)
{
    if (![request isKindOfClass:[NSMutableURLRequest class]] || !tb_is_apple_host(request.URL)) {
        return;
    }
    tb_set_header(request, @"Xcode", kTBClientAppName);
    tb_set_header(request, @"com.apple.dt.Xcode", kTBClientBundleId);
    tb_set_header(request, @"com.apple.gs.xcode.auth", kTBAppInfo);
}

static NSURLRequest *tb_request_with_identity(NSURLRequest *request)
{
    if (![request isKindOfClass:[NSURLRequest class]] || !tb_is_apple_host(request.URL)) {
        return request;
    }
    if ([request valueForHTTPHeaderField:kTBClientAppName].length != 0 ||
        [request valueForHTTPHeaderField:kTBClientBundleId].length != 0) {
        return request;
    }
    NSMutableURLRequest *mutable = [request mutableCopy];
    tb_add_identity_headers(mutable);
    return mutable;
}

static void tb_set_value(id self, SEL cmd, NSString *value, NSString *field)
{
    g_set_value(self, cmd, value, field);
    tb_add_identity_headers(self);
}

static void tb_add_value(id self, SEL cmd, NSString *value, NSString *field)
{
    g_add_value(self, cmd, value, field);
    tb_add_identity_headers(self);
}

static void tb_set_all(id self, SEL cmd, NSDictionary *fields)
{
    g_set_all(self, cmd, fields);
    tb_add_identity_headers(self);
}

static NSURLSessionDataTask *(*g_data_task_completion)(id, SEL, NSURLRequest *, void *);
static NSURLSessionDataTask *tb_data_task_completion(id self, SEL cmd, NSURLRequest *request, void *completion)
{
    return g_data_task_completion(self, cmd, tb_request_with_identity(request), completion);
}

static NSURLSessionDataTask *(*g_data_task_delegate)(id, SEL, NSURLRequest *, id);
static NSURLSessionDataTask *tb_data_task_delegate(id self, SEL cmd, NSURLRequest *request, id delegate)
{
    return g_data_task_delegate(self, cmd, tb_request_with_identity(request), delegate);
}

static NSURLSessionUploadTask *(*g_upload_data_completion)(id, SEL, NSURLRequest *, NSData *, void *);
static NSURLSessionUploadTask *tb_upload_data_completion(id self, SEL cmd, NSURLRequest *request, NSData *data, void *completion)
{
    return g_upload_data_completion(self, cmd, tb_request_with_identity(request), data, completion);
}

static NSURLSessionUploadTask *(*g_upload_data_delegate)(id, SEL, NSURLRequest *, NSData *, id);
static NSURLSessionUploadTask *tb_upload_data_delegate(id self, SEL cmd, NSURLRequest *request, NSData *data, id delegate)
{
    return g_upload_data_delegate(self, cmd, tb_request_with_identity(request), data, delegate);
}

static NSURLSessionUploadTask *(*g_upload_file_completion)(id, SEL, NSURLRequest *, NSURL *, void *);
static NSURLSessionUploadTask *tb_upload_file_completion(id self, SEL cmd, NSURLRequest *request, NSURL *file, void *completion)
{
    return g_upload_file_completion(self, cmd, tb_request_with_identity(request), file, completion);
}

static NSURLSessionUploadTask *(*g_upload_file_delegate)(id, SEL, NSURLRequest *, NSURL *, id);
static NSURLSessionUploadTask *tb_upload_file_delegate(id self, SEL cmd, NSURLRequest *request, NSURL *file, id delegate)
{
    return g_upload_file_delegate(self, cmd, tb_request_with_identity(request), file, delegate);
}

static NSURLSessionDownloadTask *(*g_download_completion)(id, SEL, NSURLRequest *, void *);
static NSURLSessionDownloadTask *tb_download_completion(id self, SEL cmd, NSURLRequest *request, void *completion)
{
    return g_download_completion(self, cmd, tb_request_with_identity(request), completion);
}

static NSURLSessionDownloadTask *(*g_download_delegate)(id, SEL, NSURLRequest *, id);
static NSURLSessionDownloadTask *tb_download_delegate(id self, SEL cmd, NSURLRequest *request, id delegate)
{
    return g_download_delegate(self, cmd, tb_request_with_identity(request), delegate);
}

static void tb_replace(Class cls, SEL selector, IMP replacement, IMP *original)
{
    Method method = class_getInstanceMethod(cls, selector);
    if (method == NULL) {
        return;
    }
    *original = method_getImplementation(method);
    method_setImplementation(method, replacement);
}

__attribute__((constructor)) static void tb_auth_compat_init(void)
{
    @autoreleasepool {
        Class requestClass = [NSMutableURLRequest class];
        tb_replace(requestClass, @selector(setValue:forHTTPHeaderField:),
                   (IMP)tb_set_value, (IMP *)&g_set_value);
        tb_replace(requestClass, @selector(addValue:forHTTPHeaderField:),
                   (IMP)tb_add_value, (IMP *)&g_add_value);
        tb_replace(requestClass, @selector(setAllHTTPHeaderFields:),
                   (IMP)tb_set_all, (IMP *)&g_set_all);

        Class sessionClass = [NSURLSession class];
        tb_replace(sessionClass, @selector(dataTaskWithRequest:completionHandler:),
                   (IMP)tb_data_task_completion, (IMP *)&g_data_task_completion);
        tb_replace(sessionClass, @selector(dataTaskWithRequest:delegate:),
                   (IMP)tb_data_task_delegate, (IMP *)&g_data_task_delegate);
        tb_replace(sessionClass, @selector(uploadTaskWithRequest:fromData:completionHandler:),
                   (IMP)tb_upload_data_completion, (IMP *)&g_upload_data_completion);
        tb_replace(sessionClass, @selector(uploadTaskWithRequest:fromData:delegate:),
                   (IMP)tb_upload_data_delegate, (IMP *)&g_upload_data_delegate);
        tb_replace(sessionClass, @selector(uploadTaskWithRequest:fromFile:completionHandler:),
                   (IMP)tb_upload_file_completion, (IMP *)&g_upload_file_completion);
        tb_replace(sessionClass, @selector(uploadTaskWithRequest:fromFile:delegate:),
                   (IMP)tb_upload_file_delegate, (IMP *)&g_upload_file_delegate);
        tb_replace(sessionClass, @selector(downloadTaskWithRequest:completionHandler:),
                   (IMP)tb_download_completion, (IMP *)&g_download_completion);
        tb_replace(sessionClass, @selector(downloadTaskWithRequest:delegate:),
                   (IMP)tb_download_delegate, (IMP *)&g_download_delegate);
    }
}
