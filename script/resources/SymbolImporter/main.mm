//
//  Created by ktiays on 2026/9/25.
//  Copyright (c) 2026 ktiays. All rights reserved.
//

// Build tool: imports the system symbols listed in Resources/System.json as layered vector outlines into a
// directory outside the source tree (the build directory, or one a deployment packages); the outlines are
// never committed. It reads CoreUI's vector glyph behind NSSymbolImageRep, records its unrounded metrics
// at a 100 pt reference, captures the drawn layers through a PDF context and verifies every variant
// against CoreUI's own drawing.

#import <AppKit/AppKit.h>
#import <objc/message.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace {
constexpr double referencePointSize = 100;
constexpr double verificationScale = 3;

struct Weight {
    const char *name;
    NSFontWeight fontWeight;
    long glyphWeight;
};

const Weight weights[] = {
    {"ultraLight", NSFontWeightUltraLight, 1},
    {"thin", NSFontWeightThin, 2},
    {"light", NSFontWeightLight, 3},
    {"regular", NSFontWeightRegular, 4},
    {"medium", NSFontWeightMedium, 5},
    {"semibold", NSFontWeightSemibold, 6},
    {"bold", NSFontWeightBold, 7},
    {"heavy", NSFontWeightHeavy, 8},
    {"black", NSFontWeightBlack, 9},
};

struct Scale {
    const char *name;
    NSImageSymbolScale symbolScale;
    long glyphSize;
};

const Scale scales[] = {
    {"small", NSImageSymbolScaleSmall, 1},
    {"medium", NSImageSymbolScaleMedium, 2},
    {"large", NSImageSymbolScaleLarge, 3},
};

struct Point {
    double x;
    double y;
};

struct Command {
    char verb;
    std::vector<Point> points;
};

struct Layer {
    bool clears = false;
    bool evenOdd = false;
    std::vector<Command> commands;
};

struct Glyph {
    id object = nil;
    double scale = 1;
    CGRect alignmentRect = CGRectZero;
    CGRect contentBounds = CGRectZero;
    double baselineOffset = 0;
};

[[noreturn]] void fail(const std::string &message) {
    std::fprintf(stderr, "SymbolImporter: %s\n", message.c_str());
    std::exit(1);
}

template <class T> T send(id object, const char *selector) {
    const SEL sel = sel_registerName(selector);
    if (![object respondsToSelector:sel]) {
        fail(std::string("vector glyph does not respond to ") + selector);
    }
    return reinterpret_cast<T (*)(id, SEL)>(objc_msgSend)(object, sel);
}

Glyph loadGlyph(NSString *name, double pointSize, const Weight &weight, const Scale &scale) {
    auto configuration = [NSImageSymbolConfiguration configurationWithPointSize:pointSize
                                                                         weight:weight.fontWeight
                                                                          scale:scale.symbolScale];
    NSImage *image = [[NSImage imageWithSystemSymbolName:name
                                accessibilityDescription:nil] imageWithSymbolConfiguration:configuration];
    if (!image) {
        fail(std::string("unknown system symbol ") + name.UTF8String);
    }
    NSImageRep *representation = image.representations.firstObject;
    if (![representation respondsToSelector:sel_registerName("vectorGlyph")]) {
        fail("symbol image has no vector glyph");
    }
    Glyph glyph;
    glyph.object = send<id>(representation, "vectorGlyph");
    if (send<long>(glyph.object, "glyphWeight") != weight.glyphWeight ||
        send<long>(glyph.object, "glyphSize") != scale.glyphSize) {
        fail(std::string("unexpected glyph variant for ") + name.UTF8String);
    }
    glyph.scale = send<double>(glyph.object, "scale");
    glyph.alignmentRect = send<CGRect>(glyph.object, "alignmentRectUnrounded");
    glyph.contentBounds = send<CGRect>(glyph.object, "contentBoundsUnrounded");
    glyph.baselineOffset = send<double>(glyph.object, "baselineOffsetUnrounded");
    if (!(glyph.scale > 0) || !CGPointEqualToPoint(glyph.contentBounds.origin, CGPointZero)) {
        fail("unexpected vector glyph geometry");
    }
    return glyph;
}

void drawGlyph(const Glyph &glyph, CGContextRef context) {
    reinterpret_cast<void (*)(id, SEL, CGContextRef)>(objc_msgSend)(
        glyph.object, sel_registerName("drawInContext:"), context
    );
}

struct ScanState {
    CGAffineTransform transform = CGAffineTransformIdentity;
    double alpha = 1;
};

struct Scan {
    CGPDFContentStreamRef stream = nullptr;
    std::vector<ScanState> stack{ScanState{}};
    std::vector<Command> path;
    std::vector<Layer> layers;
    std::string error;
};

Scan &scanOf(void *info) {
    return *static_cast<Scan *>(info);
}

bool popNumbers(CGPDFScannerRef scanner, double *values, int count) {
    for (int index = count - 1; index >= 0; --index) {
        CGPDFReal value = 0;
        if (!CGPDFScannerPopNumber(scanner, &value)) {
            return false;
        }
        values[index] = value;
    }
    return true;
}

void appendPoints(CGPDFScannerRef scanner, void *info, char verb, int count) {
    auto &scan = scanOf(info);
    double values[6] = {};
    if (!popNumbers(scanner, values, count * 2)) {
        scan.error = "malformed path operator";
        return;
    }
    Command command{verb, {}};
    for (int index = 0; index < count; ++index) {
        const auto point = CGPointApplyAffineTransform(
            CGPointMake(values[index * 2], values[index * 2 + 1]), scan.stack.back().transform
        );
        command.points.push_back({point.x, point.y});
    }
    scan.path.push_back(std::move(command));
}

void fillPath(void *info, bool evenOdd) {
    auto &scan = scanOf(info);
    const double alpha = scan.stack.back().alpha;
    if (alpha != 0 && alpha != 1) {
        scan.error = "partially transparent layer";
        return;
    }
    // CoreUI knocks layers out with a clear blend; the PDF context records it as a zero-alpha fill.
    scan.layers.push_back({alpha == 0, evenOdd, std::move(scan.path)});
    scan.path.clear();
}

void unsupported(CGPDFScannerRef, void *info) {
    scanOf(info).error = "unsupported drawing operator";
}

std::vector<Layer> captureLayers(const Glyph &glyph) {
    NSMutableData *data = [NSMutableData data];
    CGDataConsumerRef consumer = CGDataConsumerCreateWithCFData((__bridge CFMutableDataRef)data);
    const CGRect box = CGRectMake(0, 0, 1000, 1000);
    CGContextRef context = CGPDFContextCreate(consumer, &box, nullptr);
    CGDataConsumerRelease(consumer);
    CGPDFContextBeginPage(context, nullptr);
    drawGlyph(glyph, context);
    CGPDFContextEndPage(context);
    CGPDFContextClose(context);
    CGContextRelease(context);

    CGDataProviderRef provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
    CGPDFDocumentRef document = CGPDFDocumentCreateWithProvider(provider);
    CGDataProviderRelease(provider);
    CGPDFPageRef page = CGPDFDocumentGetPage(document, 1);
    CGPDFOperatorTableRef table = CGPDFOperatorTableCreate();
    CGPDFOperatorTableSetCallback(table, "q", [](CGPDFScannerRef, void *info) {
        auto &scan = scanOf(info);
        scan.stack.push_back(scan.stack.back());
    });
    CGPDFOperatorTableSetCallback(table, "Q", [](CGPDFScannerRef, void *info) {
        auto &scan = scanOf(info);
        if (scan.stack.size() > 1) {
            scan.stack.pop_back();
        }
    });
    CGPDFOperatorTableSetCallback(table, "cm", [](CGPDFScannerRef scanner, void *info) {
        auto &scan = scanOf(info);
        double v[6] = {};
        if (!popNumbers(scanner, v, 6)) {
            scan.error = "malformed cm";
            return;
        }
        auto &state = scan.stack.back();
        state.transform = CGAffineTransformConcat(
            CGAffineTransformMake(v[0], v[1], v[2], v[3], v[4], v[5]), state.transform
        );
    });
    CGPDFOperatorTableSetCallback(table, "gs", [](CGPDFScannerRef scanner, void *info) {
        auto &scan = scanOf(info);
        const char *name = nullptr;
        if (!CGPDFScannerPopName(scanner, &name)) {
            scan.error = "malformed gs";
            return;
        }
        CGPDFObjectRef object = CGPDFContentStreamGetResource(scan.stream, "ExtGState", name);
        CGPDFDictionaryRef dictionary = nullptr;
        if (!object || !CGPDFObjectGetValue(object, kCGPDFObjectTypeDictionary, &dictionary)) {
            scan.error = "missing graphics state";
            return;
        }
        const char *blendMode = nullptr;
        if (CGPDFDictionaryGetName(dictionary, "BM", &blendMode) && std::string(blendMode) != "Normal") {
            scan.error = "unsupported blend mode";
            return;
        }
        CGPDFReal alpha = 0;
        if (CGPDFDictionaryGetNumber(dictionary, "ca", &alpha)) {
            scan.stack.back().alpha = alpha;
        }
    });
    CGPDFOperatorTableSetCallback(table, "m", [](CGPDFScannerRef scanner, void *info) {
        appendPoints(scanner, info, 'M', 1);
    });
    CGPDFOperatorTableSetCallback(table, "l", [](CGPDFScannerRef scanner, void *info) {
        appendPoints(scanner, info, 'L', 1);
    });
    CGPDFOperatorTableSetCallback(table, "c", [](CGPDFScannerRef scanner, void *info) {
        appendPoints(scanner, info, 'C', 3);
    });
    CGPDFOperatorTableSetCallback(table, "v", [](CGPDFScannerRef scanner, void *info) {
        auto &scan = scanOf(info);
        appendPoints(scanner, info, 'C', 2);
        if (scan.error.empty() && scan.path.size() > 1) {
            auto &command = scan.path.back();
            const auto &previous = scan.path[scan.path.size() - 2].points;
            if (previous.empty()) {
                scan.error = "v without current point";
                return;
            }
            command.points.insert(command.points.begin(), previous.back());
        }
    });
    CGPDFOperatorTableSetCallback(table, "y", [](CGPDFScannerRef scanner, void *info) {
        auto &scan = scanOf(info);
        appendPoints(scanner, info, 'C', 2);
        if (scan.error.empty()) {
            auto &command = scan.path.back();
            command.points.push_back(command.points.back());
        }
    });
    CGPDFOperatorTableSetCallback(table, "h", [](CGPDFScannerRef, void *info) {
        scanOf(info).path.push_back({'Z', {}});
    });
    CGPDFOperatorTableSetCallback(table, "re", [](CGPDFScannerRef scanner, void *info) {
        auto &scan = scanOf(info);
        double v[4] = {};
        if (!popNumbers(scanner, v, 4)) {
            scan.error = "malformed re";
            return;
        }
        const auto &transform = scan.stack.back().transform;
        const CGPoint corners[] = {
            {v[0], v[1]}, {v[0] + v[2], v[1]}, {v[0] + v[2], v[1] + v[3]}, {v[0], v[1] + v[3]}
        };
        for (int index = 0; index < 4; ++index) {
            const auto point = CGPointApplyAffineTransform(corners[index], transform);
            scan.path.push_back({index == 0 ? 'M' : 'L', {{point.x, point.y}}});
        }
        scan.path.push_back({'Z', {}});
    });
    CGPDFOperatorTableSetCallback(table, "f", [](CGPDFScannerRef, void *info) { fillPath(info, false); });
    CGPDFOperatorTableSetCallback(table, "F", [](CGPDFScannerRef, void *info) { fillPath(info, false); });
    CGPDFOperatorTableSetCallback(table, "f*", [](CGPDFScannerRef, void *info) { fillPath(info, true); });
    // Colors are ignored: symbols are imported as monochrome template coverage.
    for (const char *name :
         {"cs", "sc", "scn", "g", "rg", "k", "CS", "SC", "SCN", "G", "RG", "K", "ri", "i"}) {
        CGPDFOperatorTableSetCallback(table, name, [](CGPDFScannerRef, void *) {});
    }
    for (const char *name :
         {"S", "s", "B", "B*", "b", "b*", "W", "W*", "n", "Do", "sh", "BI", "BT", "d0", "d1"}) {
        CGPDFOperatorTableSetCallback(table, name, unsupported);
    }
    Scan scan;
    scan.stream = CGPDFContentStreamCreateWithPage(page);
    CGPDFScannerRef scanner = CGPDFScannerCreate(scan.stream, table, &scan);
    const bool scanned = CGPDFScannerScan(scanner);
    CGPDFScannerRelease(scanner);
    CGPDFContentStreamRelease(scan.stream);
    CGPDFOperatorTableRelease(table);
    CGPDFDocumentRelease(document);
    if (!scanned || !scan.error.empty() || !scan.path.empty() || scan.layers.empty()) {
        fail("vector capture failed: " + (scan.error.empty() ? std::string("no layers") : scan.error));
    }
    return scan.layers;
}

// Converts captured glyph pixels to points per 1 pt of point size, relative to the alignment
// rect origin with y up.
std::vector<Layer> normalizedLayers(std::vector<Layer> layers, const Glyph &glyph) {
    const double factor = 1 / (glyph.scale * referencePointSize);
    for (auto &layer : layers) {
        for (auto &command : layer.commands) {
            for (auto &point : command.points) {
                point = {point.x * factor, point.y * factor};
            }
        }
    }
    return layers;
}

struct Metrics {
    double contentWidth;
    double contentHeight;
    CGRect alignmentRect;
};

Metrics normalizedMetrics(const Glyph &glyph) {
    const double factor = 1 / referencePointSize;
    const auto &a = glyph.alignmentRect;
    return {
        glyph.contentBounds.size.width * factor,
        glyph.contentBounds.size.height * factor,
        CGRectMake(a.origin.x * factor, a.origin.y * factor, a.size.width * factor, a.size.height * factor)
    };
}

// UIKit's box rule (VectorGlyphImageSource): the box covers the content bounds and the alignment
// rect; the margins round to pixels and the alignment size rounds up.
long leadingPixels(double origin, double scale) {
    return std::lround(std::max(origin, 0.0) * scale);
}

long pixelExtent(double origin, double length, double content, double scale) {
    return leadingPixels(origin, scale) + static_cast<long>(std::ceil(length * scale - 1e-9)) +
           std::lround(std::max(content - origin - length, 0.0) * scale);
}

CGContextRef makeBitmap(size_t width, size_t height) {
    CGColorSpaceRef space = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(
        nullptr,
        width,
        height,
        8,
        width * 4,
        space,
        kCGBitmapByteOrder32Little | static_cast<CGBitmapInfo>(kCGImageAlphaPremultipliedFirst)
    );
    CGColorSpaceRelease(space);
    return context;
}

// Compares the normalized outlines at a point size against CoreUI drawing the glyph resolved at
// that size. Returns the largest alpha difference.
int verify(
    NSString *name,
    const std::vector<Layer> &layers,
    const Metrics &metrics,
    double pointSize,
    const Weight &weight,
    const Scale &scale
) {
    const auto glyph = loadGlyph(name, pointSize, weight, scale);
    const double s = verificationScale;
    const auto &a = glyph.alignmentRect;
    const long width = pixelExtent(a.origin.x, a.size.width, glyph.contentBounds.size.width, s);
    const long height = pixelExtent(a.origin.y, a.size.height, glyph.contentBounds.size.height, s);
    const auto &n = metrics.alignmentRect;
    if (width != pixelExtent(
                     n.origin.x * pointSize, n.size.width * pointSize, metrics.contentWidth * pointSize, s
                 ) ||
        height != pixelExtent(
                      n.origin.y * pointSize, n.size.height * pointSize, metrics.contentHeight * pointSize, s
                  )) {
        fail(std::string("metrics do not scale linearly for ") + name.UTF8String);
    }
    CGContextRef reference = makeBitmap(width, height);
    CGContextRef candidate = makeBitmap(width, height);
    CGContextTranslateCTM(reference, leadingPixels(a.origin.x, s), leadingPixels(a.origin.y, s));
    CGContextScaleCTM(reference, s / glyph.scale, s / glyph.scale);
    drawGlyph(glyph, reference);
    CGContextTranslateCTM(
        candidate, leadingPixels(n.origin.x * pointSize, s), leadingPixels(n.origin.y * pointSize, s)
    );
    CGContextScaleCTM(candidate, pointSize * s, pointSize * s);
    CGContextSetRGBFillColor(candidate, 0, 0, 0, 1);
    for (const auto &layer : layers) {
        for (const auto &command : layer.commands) {
            const auto &p = command.points;
            switch (command.verb) {
                case 'M':
                    CGContextMoveToPoint(candidate, p[0].x, p[0].y);
                    break;
                case 'L':
                    CGContextAddLineToPoint(candidate, p[0].x, p[0].y);
                    break;
                case 'C':
                    CGContextAddCurveToPoint(candidate, p[0].x, p[0].y, p[1].x, p[1].y, p[2].x, p[2].y);
                    break;
                default:
                    CGContextClosePath(candidate);
                    break;
            }
        }
        CGContextSetBlendMode(candidate, layer.clears ? kCGBlendModeClear : kCGBlendModeNormal);
        if (layer.evenOdd) {
            CGContextEOFillPath(candidate);
        } else {
            CGContextFillPath(candidate);
        }
    }
    const auto *expected = static_cast<const uint8_t *>(CGBitmapContextGetData(reference));
    const auto *actual = static_cast<const uint8_t *>(CGBitmapContextGetData(candidate));
    int difference = 0;
    for (long index = 3; index < width * height * 4; index += 4) {
        difference = std::max(difference, std::abs(expected[index] - actual[index]));
    }
    CGContextRelease(reference);
    CGContextRelease(candidate);
    return difference;
}

std::string number(double value) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%.6f", value);
    std::string text = buffer;
    while (text.back() == '0') {
        text.pop_back();
    }
    if (text.back() == '.') {
        text.pop_back();
    }
    return text == "-0" ? "0" : text;
}

std::string pathData(const std::vector<Command> &commands) {
    std::string text;
    for (const auto &command : commands) {
        text += command.verb;
        for (size_t index = 0; index < command.points.size(); ++index) {
            text +=
                (index ? " " : "") + number(command.points[index].x) + " " + number(command.points[index].y);
        }
    }
    return text;
}
} // namespace

int main(int argc, const char **argv) {
    @autoreleasepool {
        if (argc != 3) {
            std::fprintf(stderr, "usage: SymbolImporter <System.json> <output directory>\n");
            return 2;
        }
        NSString *manifestPath = [NSString stringWithUTF8String:argv[1]];
        NSString *outputDirectory = [NSString stringWithUTF8String:argv[2]];
        NSData *manifestData = [NSData dataWithContentsOfFile:manifestPath];
        NSDictionary *manifest =
            manifestData ? [NSJSONSerialization JSONObjectWithData:manifestData options:0 error:nil] : nil;
        NSArray<NSString *> *symbols = manifest[@"symbols"];
        if (![symbols isKindOfClass:[NSArray class]]) {
            fail("manifest has no symbols list");
        }
        [NSFileManager.defaultManager createDirectoryAtPath:outputDirectory
                                withIntermediateDirectories:YES
                                                 attributes:nil
                                                      error:nil];
        int worst = 0;
        for (NSString *name in symbols) {
            std::string json = "{\n  \"name\": \"" + std::string(name.UTF8String) + "\",\n  \"variants\": [";
            bool firstVariant = true;
            for (const auto &scale : scales) {
                for (const auto &weight : weights) {
                    const auto glyph = loadGlyph(name, referencePointSize, weight, scale);
                    const auto layers = normalizedLayers(captureLayers(glyph), glyph);
                    const auto metrics = normalizedMetrics(glyph);
                    for (const double pointSize : {17.0, referencePointSize}) {
                        const int difference = verify(name, layers, metrics, pointSize, weight, scale);
                        worst = std::max(worst, difference);
                        // Separately antialiased layer seams can differ by a few levels at large sizes.
                        if (difference > 16) {
                            fail(
                                std::string(name.UTF8String) + " " + weight.name + "/" + scale.name +
                                " differs from CoreUI by " + std::to_string(difference) + " alpha levels"
                            );
                        }
                    }
                    const auto &a = metrics.alignmentRect;
                    json +=
                        std::string(firstVariant ? "" : ",") + "\n    {\n      \"weight\": \"" + weight.name +
                        "\",\n      \"scale\": \"" + scale.name + "\",\n      \"contentSize\": [" +
                        number(metrics.contentWidth) + ", " + number(metrics.contentHeight) +
                        "],\n      \"alignmentRect\": [" + number(a.origin.x) + ", " + number(a.origin.y) +
                        ", " + number(a.size.width) + ", " + number(a.size.height) +
                        "],\n      \"baselineOffset\": " + number(glyph.baselineOffset / referencePointSize) +
                        ",\n      \"layers\": [";
                    for (size_t index = 0; index < layers.size(); ++index) {
                        json += std::string(index ? "," : "") + "\n        {\"operation\": \"" +
                                (layers[index].clears ? "clear" : "fill") + "\", \"fillRule\": \"" +
                                (layers[index].evenOdd ? "evenOdd" : "nonZero") + "\", \"path\": \"" +
                                pathData(layers[index].commands) + "\"}";
                    }
                    json += "\n      ]\n    }";
                    firstVariant = false;
                }
            }
            json += "\n  ]\n}\n";
            NSString *path = [outputDirectory
                stringByAppendingPathComponent:[name stringByAppendingPathExtension:@"json"]];
            if (![[NSString stringWithUTF8String:json.c_str()] writeToFile:path
                                                                atomically:YES
                                                                  encoding:NSUTF8StringEncoding
                                                                     error:nil]) {
                fail("cannot write " + std::string(path.UTF8String));
            }
            std::printf("%s\n", name.UTF8String);
        }
        // Written last: the build treats Import.json as the stamp of a complete import. The
        // outlines depend on the OS that drew them, so the OS build is recorded with them.
        NSDictionary *record = @{
            @"source" : NSProcessInfo.processInfo.operatingSystemVersionString,
            @"symbols" : symbols,
        };
        NSData *recordData =
            [NSJSONSerialization dataWithJSONObject:record
                                            options:NSJSONWritingPrettyPrinted | NSJSONWritingSortedKeys
                                              error:nil];
        NSMutableData *output = [recordData mutableCopy];
        [output appendBytes:"\n" length:1];
        if (![output writeToFile:[outputDirectory stringByAppendingPathComponent:@"Import.json"]
                      atomically:YES]) {
            fail("cannot write Import.json");
        }
        std::printf("Imported %lu symbols; largest alpha difference from CoreUI: %d\n", symbols.count, worst);
    }
    return 0;
}
