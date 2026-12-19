#import "FrameRate.h"

// This preference is private to WebKit. Limit it to this app's web view,
// and use WebKit's default scheduling if the feature is not available.
@interface WKPreferences (GunZRefresh)
+ (NSArray *)_features;
- (void)_setEnabled:(BOOL)enabled forFeature:(id)feature;
- (BOOL)_isEnabledForFeature:(id)feature;
@end

BOOL SetHighRefresh(WKPreferences *preferences, BOOL enabled) {
    @try {
        if (![WKPreferences respondsToSelector:@selector(_features)] ||
            ![preferences respondsToSelector:@selector(_setEnabled:forFeature:)]) return NO;
        for (id feature in [WKPreferences _features]) {
            if (![feature respondsToSelector:@selector(key)]) continue;
            if (![[feature valueForKey:@"key"] isEqualToString:@"PreferPageRenderingUpdatesNear60FPSEnabled"]) continue;
            [preferences _setEnabled:!enabled forFeature:feature];
            return ![preferences respondsToSelector:@selector(_isEnabledForFeature:)] ||
                   [preferences _isEnabledForFeature:feature] == !enabled;
        }
    } @catch (NSException *exception) {
        NSLog(@"WebKit refresh preference unavailable: %@", exception.name);
    }
    return NO;
}
