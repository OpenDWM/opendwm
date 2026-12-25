// wucsuite's pages (included by wucsuite.cpp only).

static void Shapes()
{
    auto fill = [](Color c) { return [c](CompositionSpriteShape const &s) { s.FillBrush(Solid(c)); }; };
    auto stroke = [](Color c, float t) {
        return [c, t](CompositionSpriteShape const &s) {
            s.StrokeBrush(Solid(c));
            s.StrokeThickness(t);
        };
    };
    auto rect = [] {
        auto g = g_c.CreateRectangleGeometry();
        g.Offset({10, 10});
        g.Size({90, 50});
        return g;
    };
    auto rrect = [] {
        auto g = g_c.CreateRoundedRectangleGeometry();
        g.Offset({10, 10});
        g.Size({90, 50});
        g.CornerRadius({20, 12});
        return g;
    };
    auto ell = [] {
        auto g = g_c.CreateEllipseGeometry();
        g.Center({55, 40});
        g.Radius({45, 30});
        return g;
    };
    auto line = [] {
        auto g = g_c.CreateLineGeometry();
        g.Start({10, 65});
        g.End({110, 15});
        return g;
    };
    Color red = C(230, 60, 40), green = C(60, 200, 90), white = C(255, 255, 255);
    Cell("shape.rect", [&](auto &v) { v.Children().InsertAtTop(Shape(fill(red), rect())); });
    Cell("shape.rounded", [&](auto &v) { v.Children().InsertAtTop(Shape(fill(red), rrect())); });
    Cell("shape.ellipse", [&](auto &v) { v.Children().InsertAtTop(Shape(fill(red), ell())); });
    Cell("shape.path.star", [&](auto &v) { v.Children().InsertAtTop(Shape(fill(green), g_c.CreatePathGeometry(Star(38)))); });
    Cell("shape.path.curve", [&](auto &v) { v.Children().InsertAtTop(Shape(fill(green), g_c.CreatePathGeometry(Curve(true)))); });
    Cell("stroke.rect", [&](auto &v) { v.Children().InsertAtTop(Shape(stroke(white, 4), rect())); });
    Cell("stroke.rounded", [&](auto &v) { v.Children().InsertAtTop(Shape(stroke(white, 4), rrect())); });
    Cell("stroke.ellipse", [&](auto &v) { v.Children().InsertAtTop(Shape(stroke(white, 4), ell())); });
    Cell("stroke.line", [&](auto &v) { v.Children().InsertAtTop(Shape(stroke(white, 6), line())); });
    Cell("stroke.curve", [&](auto &v) { v.Children().InsertAtTop(Shape(stroke(white, 5), g_c.CreatePathGeometry(Curve(false)))); });
    Cell("stroke.star.miter", [&](auto &v) { v.Children().InsertAtTop(Shape(stroke(white, 5), g_c.CreatePathGeometry(Star(34)))); });
    auto join = [&](const char *name, CompositionStrokeLineJoin j, float limit) {
        Cell(name, [&, j, limit](auto &v) {
            v.Children().InsertAtTop(Shape(
                [&](auto &s) {
                    stroke(white, 9)(s);
                    s.StrokeLineJoin(j);
                    s.StrokeMiterLimit(limit);
                },
                g_c.CreatePathGeometry(Path([](ID2D1GeometrySink *p) {
                    p->BeginFigure({15, 65}, D2D1_FIGURE_BEGIN_HOLLOW);
                    p->AddLine({45, 15});
                    p->AddLine({60, 65});
                    p->AddLine({105, 40});
                    p->EndFigure(D2D1_FIGURE_END_OPEN);
                }))));
        });
    };
    join("join.miter", CompositionStrokeLineJoin::Miter, 10);
    join("join.miter.limit1", CompositionStrokeLineJoin::Miter, 1);
    join("join.bevel", CompositionStrokeLineJoin::Bevel, 1);
    join("join.round", CompositionStrokeLineJoin::Round, 1);
    join("join.miterorbevel", CompositionStrokeLineJoin::MiterOrBevel, 2);
    auto cap = [&](const char *name, CompositionStrokeCap a, CompositionStrokeCap b) {
        Cell(name, [&, a, b](auto &v) {
            v.Children().InsertAtTop(Shape(
                [&](auto &s) {
                    stroke(white, 14)(s);
                    s.StrokeStartCap(a);
                    s.StrokeEndCap(b);
                },
                [] {
                    auto g = g_c.CreateLineGeometry();
                    g.Start({25, 55});
                    g.End({90, 25});
                    return g;
                }()));
        });
    };
    cap("cap.flat.square", CompositionStrokeCap::Flat, CompositionStrokeCap::Square);
    cap("cap.round.triangle", CompositionStrokeCap::Round, CompositionStrokeCap::Triangle);
    auto dash = [&](const char *name, CompositionStrokeCap c, float off, std::vector<float> a) {
        Cell(name, [&, c, off, a](auto &v) {
            v.Children().InsertAtTop(Shape(
                [&](auto &s) {
                    stroke(white, 5)(s);
                    s.StrokeDashCap(c);
                    s.StrokeDashOffset(off);
                    for (float f : a)
                        s.StrokeDashArray().Append(f);
                },
                rect()));
        });
    };
    dash("dash.flat", CompositionStrokeCap::Flat, 0, {3, 2});
    dash("dash.round", CompositionStrokeCap::Round, 1, {3, 2, 0, 2});
    dash("dash.odd.triangle", CompositionStrokeCap::Triangle, 0, {4, 2, 1});
    auto geometry = [&](int kind) {
        CompositionGeometry g{nullptr};
        if (kind == 0)
            g = ell();
        else if (kind == 1)
            g = rect();
        else
            g = g_c.CreatePathGeometry(Curve(false));
        return g;
    };
    auto trim = [&](const char *name, float a, float b, float o, int kind) {
        Cell(name, [&, a, b, o, kind](auto &v) {
            CompositionGeometry g = geometry(kind);
            g.TrimStart(a);
            g.TrimEnd(b);
            g.TrimOffset(o);
            v.Children().InsertAtTop(Shape(
                [&](auto &s) {
                    stroke(white, 5)(s);
                    s.FillBrush(Solid(C(230, 60, 40, 128)));
                },
                g));
        });
    };
    trim("trim.ellipse.0-.6", 0, 0.6f, 0, 0);
    trim("trim.ellipse.offset", 0.1f, 0.5f, 0.75f, 0);
    trim("trim.rect.0-.4", 0, 0.4f, 0, 1);
    trim("trim.rect.wrap", 0.2f, 0.7f, 0.5f, 1);
    trim("trim.curve", 0.25f, 0.8f, 0, 2);
    auto vb = [&](const char *name, CompositionStretch s, float h, float a) {
        Cell(name, [&, s, h, a](auto &v) {
            auto sv = Shape(fill(red), ell());
            auto b = g_c.CreateViewBox();
            b.Offset({10, 10});
            b.Size({90, 90});
            b.Stretch(s);
            b.HorizontalAlignmentRatio(h);
            b.VerticalAlignmentRatio(a);
            sv.ViewBox(b);
            v.Children().InsertAtTop(sv);
        });
    };
    vb("viewbox.fill", CompositionStretch::Fill, .5f, .5f);
    vb("viewbox.uniform", CompositionStretch::Uniform, 1, .5f);
    vb("viewbox.uniformfill", CompositionStretch::UniformToFill, .5f, 0);
    vb("viewbox.none", CompositionStretch::None, 0, 0);
    Cell("shape.container", [&](auto &v) {
        auto sv = g_c.CreateShapeVisual();
        sv.Offset({10, 10, 0});
        sv.Size({120, 80});
        auto c = g_c.CreateContainerShape();
        c.Offset({20, 5});
        c.RotationAngleInDegrees(15);
        auto a = g_c.CreateSpriteShape(rect());
        a.FillBrush(Solid(red));
        auto b = g_c.CreateSpriteShape(ell());
        b.FillBrush(Solid(C(60, 200, 90, 160)));
        b.Scale({0.5f, 0.5f});
        c.Shapes().Append(a);
        c.Shapes().Append(b);
        sv.Shapes().Append(c);
        v.Children().InsertAtTop(sv);
    });
    auto scaled = [&](const char *name, bool non) {
        Cell(name, [&, non](auto &v) {
            v.Children().InsertAtTop(Shape(
                [&](auto &s) {
                    stroke(white, 4)(s);
                    s.Scale({1.2f, 0.4f});
                    s.IsStrokeNonScaling(non);
                },
                ell()));
        });
    };
    scaled("stroke.scaled", false);
    scaled("stroke.nonscaling", true);
    Cell("shape.fill+stroke.opacity", [&](auto &v) {
        auto sv = Shape(
            [&](auto &s) {
                s.FillBrush(Solid(red));
                stroke(white, 8)(s);
            },
            rrect());
        sv.Opacity(0.5f);
        v.Children().InsertAtTop(sv);
    });
    Cell("shape.clipped.by.size", [&](auto &v) {
        auto g = g_c.CreateEllipseGeometry();
        g.Center({100, 60});
        g.Radius({60, 50});
        v.Children().InsertAtTop(Shape(fill(red), g));
    });
    Cell("shape.rotated.visual", [&](auto &v) {
        auto sv = Shape(fill(red), rrect());
        sv.CenterPoint({60, 40, 0});
        sv.RotationAngleInDegrees(30);
        v.Children().InsertAtTop(sv);
    });
    Cell("clip.geometric.ellipse", [&](auto &v) {
        auto s = Sprite(Pic());
        s.Clip(g_c.CreateGeometricClip(ell()));
        v.Children().InsertAtTop(s);
    });
    Cell("clip.geometric.path", [&](auto &v) {
        auto s = Sprite(Pic());
        s.Clip(g_c.CreateGeometricClip(g_c.CreatePathGeometry(Star(40))));
        v.Children().InsertAtTop(s);
    });
    Cell("clip.geometric.viewbox", [&](auto &v) {
        auto s = Sprite(Pic());
        auto c = g_c.CreateGeometricClip(ell());
        auto b = g_c.CreateViewBox();
        b.Size({110, 160});
        b.Stretch(CompositionStretch::Uniform);
        c.ViewBox(b);
        s.Clip(c);
        v.Children().InsertAtTop(s);
    });
    Cell("clip.geometric.transform", [&](auto &v) {
        auto s = Sprite(Pic());
        auto c = g_c.CreateGeometricClip(rrect());
        c.CenterPoint({60, 40});
        c.RotationAngleInDegrees(25);
        s.Clip(c);
        v.Children().InsertAtTop(s);
    });
    Cell("clip.inset.offset", [&](auto &v) {
        auto s = Sprite(Pic());
        auto c = g_c.CreateInsetClip(20, 10, 30, 15);
        s.Clip(c);
        v.Children().InsertAtTop(s);
    });
}

static void Brushes()
{
    std::vector<std::pair<float, Color>> three = {{0, C(255, 0, 0)}, {0.5f, C(255, 255, 0)}, {1, C(0, 80, 255)}};
    std::vector<std::pair<float, Color>> alpha = {{0, C(255, 255, 255, 255)}, {1, C(255, 255, 255, 0)}};
    auto lin = [&](float2 a, float2 b, std::vector<std::pair<float, Color>> s) {
        auto g = Stops(g_c.CreateLinearGradientBrush(), s);
        g.StartPoint(a);
        g.EndPoint(b);
        return g;
    };
    auto rad = [&](std::vector<std::pair<float, Color>> s) { return Stops(g_c.CreateRadialGradientBrush(), s); };
    auto put = [](const char *n, std::function<CompositionBrush()> f) {
        Cell(n, [f](auto &v) { v.Children().InsertAtTop(Sprite(f())); });
    };
    put("lin.horizontal", [&] { return lin({0, 0}, {1, 0}, three); });
    put("lin.diagonal", [&] { return lin({0, 0}, {1, 1}, three); });
    put("lin.absolute", [&] {
        auto g = lin({20, 0}, {80, 0}, three);
        g.MappingMode(CompositionMappingMode::Absolute);
        return g;
    });
    put("lin.wrap", [&] {
        auto g = lin({0.2f, 0}, {0.5f, 0}, three);
        g.ExtendMode(CompositionGradientExtendMode::Wrap);
        return g;
    });
    put("lin.mirror", [&] {
        auto g = lin({0.2f, 0}, {0.5f, 0}, three);
        g.ExtendMode(CompositionGradientExtendMode::Mirror);
        return g;
    });
    put("lin.rgblinear", [&] {
        auto g = lin({0, 0}, {1, 0}, {{0, C(255, 0, 0)}, {1, C(0, 255, 0)}});
        g.InterpolationSpace(CompositionColorSpace::RgbLinear);
        return g;
    });
    put("lin.alpha", [&] { return lin({0, 0}, {1, 0}, alpha); });
    put("lin.transform", [&] {
        auto g = lin({0, 0}, {1, 0}, three);
        g.CenterPoint({60, 40});
        g.RotationAngleInDegrees(45);
        return g;
    });
    put("lin.relativetransform", [&] {
        auto g = lin({0, 0}, {1, 0}, three);
        g.AnchorPoint({0, 0});
        g.Offset({30, 0});
        g.Scale({0.5f, 1});
        return g;
    });
    put("rad.default", [&] { return rad(three); });
    put("rad.origin", [&] {
        auto g = rad(three);
        g.EllipseCenter({.5f, .5f});
        g.EllipseRadius({.6f, .6f});
        g.GradientOriginOffset({-.25f, .1f});
        return g;
    });
    put("rad.absolute.wrap", [&] {
        auto g = rad(three);
        g.MappingMode(CompositionMappingMode::Absolute);
        g.EllipseCenter({60, 40});
        g.EllipseRadius({25, 15});
        g.ExtendMode(CompositionGradientExtendMode::Wrap);
        return g;
    });
    put("rad.alpha", [&] { return rad(alpha); });
    Cell("lin.shape.fill", [&](auto &v) {
        auto g = g_c.CreateEllipseGeometry();
        g.Center({55, 40});
        g.Radius({45, 30});
        v.Children().InsertAtTop(Shape([&](auto &s) { s.FillBrush(lin({0, 0}, {1, 0}, three)); }, g));
    });
    Cell("lin.shape.stroke", [&](auto &v) {
        auto g = g_c.CreateEllipseGeometry();
        g.Center({55, 40});
        g.Radius({45, 30});
        v.Children().InsertAtTop(Shape([&](auto &s) { s.StrokeBrush(lin({0, 0}, {1, 0}, three)); s.StrokeThickness(10); }, g));
    });
    auto surf = [](float w, float h, std::function<void(CompositionVisualSurface const &)> f) {
        auto src = g_c.CreateContainerVisual();
        src.Size({120, 80});
        src.Children().InsertAtTop(Sprite(Pic(), 0, 0, 80, 60));
        auto s = Sprite(Solid(C(240, 0, 240, 128)), 50, 30, 60, 40);
        s.RotationAngleInDegrees(20);
        src.Children().InsertAtTop(s);
        auto vs = g_c.CreateVisualSurface();
        vs.SourceVisual(src);
        vs.SourceSize({w, h});
        f(vs);
        return g_c.CreateSurfaceBrush(vs);
    };
    put("vsurf.whole", [&] { return surf(120, 80, [](auto &) {}); });
    put("vsurf.offset", [&] { return surf(60, 40, [](auto &s) { s.SourceOffset({30, 20}); }); });
    Cell("vsurf.stretch.none", [&](auto &v) {
        auto b = surf(60, 40, [](auto &) {});
        b.Stretch(CompositionStretch::None);
        v.Children().InsertAtTop(Sprite(b));
    });
    Cell("vsurf.live.source", [&](auto &v) {
        auto src = Sprite(Pic(), 0, 0, 60, 40);
        v.Children().InsertAtTop(src);
        auto vs = g_c.CreateVisualSurface();
        vs.SourceVisual(src);
        vs.SourceSize({60, 40});
        v.Children().InsertAtTop(Sprite(g_c.CreateSurfaceBrush(vs), 70, 50, 60, 40));
    });
    auto mask = [](CompositionBrush s, CompositionBrush m) {
        auto b = g_c.CreateMaskBrush();
        b.Source(s);
        b.Mask(m);
        return b;
    };
    auto disc = [] { return g_c.CreateSurfaceBrush(Disc()); };
    put("mask.color.surface", [&] { return mask(Solid(C(230, 60, 40)), disc()); });
    put("mask.surface.surface", [&] { return mask(Pic(), disc()); });
    put("mask.surface.gradient", [&] { return mask(Pic(), lin({0, 0}, {1, 0}, alpha)); });
    put("mask.color.radial", [&] { return mask(Solid(C(230, 60, 40)), rad(alpha)); });
    put("mask.gradient.surface", [&] { return mask(lin({0, 0}, {1, 0}, three), disc()); });
    put("mask.surface.vsurf", [&] { return mask(Pic(), surf(120, 80, [](auto &) {})); });
    put("mask.effect.surface", [&] {
        return mask(Eff(make<Effect>(CLSID_D2D1Saturation, std::vector<WF::IInspectable>{F(0)},
                                     std::vector<E::IGraphicsEffectSource>{Src(L"a")}), Pic()), disc());
    });
    auto nine = [](CompositionBrush s, float i, float scale, bool hollow) {
        auto b = g_c.CreateNineGridBrush();
        b.Source(s);
        b.SetInsets(i);
        b.SetInsetScales(scale);
        b.IsCenterHollow(hollow);
        return b;
    };
    put("nine.surface", [&] { return nine(Pic(), 12, 1, false); });
    put("nine.surface.scale.hollow", [&] { return nine(Pic(), 12, 2, true); });
    put("nine.color.hollow", [&] { return nine(Solid(C(230, 60, 40)), 10, 1, true); });
    put("nine.effect", [&] {
        return nine(Eff(make<Effect>(CLSID_D2D1Saturation, std::vector<WF::IInspectable>{F(0)},
                                     std::vector<E::IGraphicsEffectSource>{Src(L"a")}), Pic()), 12, 1, false);
    });
    put("nine.vsurf", [&] { return nine(surf(80, 60, [](auto &) {}), 12, 1, false); });
    put("mask.nine", [&] { return mask(Pic(), nine(disc(), 28, 1, false)); });
    auto sb = [&](const char *n, std::function<void(CompositionSurfaceBrush const &)> f) {
        Cell(n, [f](auto &v) {
            auto b = Pic().as<CompositionSurfaceBrush>();
            f(b);
            v.Children().InsertAtTop(Sprite(b));
        });
    };
    sb("surface.uniform.left", [](auto &b) { b.Stretch(CompositionStretch::Uniform); b.HorizontalAlignmentRatio(0); });
    sb("surface.none.nearest", [](auto &b) {
        b.Stretch(CompositionStretch::None);
        b.BitmapInterpolationMode(CompositionBitmapInterpolationMode::NearestNeighbor);
        b.Scale({1.3f, 1.3f});
    });
    sb("surface.transform", [](auto &b) {
        b.Stretch(CompositionStretch::None);
        b.CenterPoint({60, 40});
        b.RotationAngleInDegrees(30);
    });
    sb("surface.snap", [](auto &b) { b.SnapToPixels(true); b.Stretch(CompositionStretch::None); b.Offset({0.4f, 0.4f}); });
    // A visual surface of a visual that is elsewhere, and itself transformed.
    auto elsewhere = [](const char *n, std::function<void(Visual const &)> f) {
        Cell(n, [f](auto &v) {
            auto src = Sprite(Pic(), 0, 0, 60, 40);
            f(src);
            v.Children().InsertAtTop(src);
            auto vs = g_c.CreateVisualSurface();
            vs.SourceVisual(src);
            vs.SourceSize({60, 40});
            v.Children().InsertAtTop(Sprite(g_c.CreateSurfaceBrush(vs), 70, 50, 60, 40));
        });
    };
    elsewhere("vsurf.source.moved", [](auto &s) { s.Offset({20, 10, 0}); });
    elsewhere("vsurf.source.scaled", [](auto &s) {
        s.Offset({10, 5, 0});
        s.Scale({0.7f, 0.7f, 1});
        s.Opacity(0.5f);
    });
    elsewhere("vsurf.source.clipped", [](auto &s) {
        s.Offset({10, 5, 0});
        s.Clip(g_c.CreateInsetClip(10, 5, 10, 5));
    });
    Cell("vsurf.source.effect", [&](auto &v) {
        auto src = g_c.CreateLayerVisual();
        src.Size({60, 40});
        src.Offset({10, 5, 0});
        src.Children().InsertAtTop(Sprite(Pic(), 10, 5, 40, 30));
        auto shadow = g_c.CreateDropShadow();
        shadow.BlurRadius(6);
        shadow.Color(C(255, 0, 255));
        src.Shadow(shadow);
        v.Children().InsertAtTop(src);
        auto vs = g_c.CreateVisualSurface();
        vs.SourceVisual(src);
        vs.SourceSize({60, 40});
        v.Children().InsertAtTop(Sprite(g_c.CreateSurfaceBrush(vs), 70, 50, 60, 40));
    });
}

static void EffectBrushes()
{
    using V = std::vector<WF::IInspectable>;
    using S = std::vector<E::IGraphicsEffectSource>;
    auto one = [](const char *n, GUID const &id, V p) {
        Cell(n, [id, p](auto &v) { v.Children().InsertAtTop(Sprite(Eff(make<Effect>(id, p, S{Src(L"a")}), Pic()))); });
    };
    auto two = [](const char *n, GUID const &id, V p) {
        Cell(n, [id, p](auto &v) {
            auto g = Stops(g_c.CreateLinearGradientBrush(), {{0, C(255, 0, 0)}, {1, C(0, 160, 255, 80)}});
            v.Children().InsertAtTop(Sprite(Eff(make<Effect>(id, p, S{Src(L"a"), Src(L"b")}), Pic(), g)));
        });
    };
    one("saturation.0", CLSID_D2D1Saturation, {F(0)});
    one("saturation.half", CLSID_D2D1Saturation, {F(0.5f)});
    one("hue.90", CLSID_D2D1HueRotation, {F(90)});
    one("matrix", CLSID_D2D1ColorMatrix, {A({0, 1, 0, 0, 0, 0, 1, 0, 1, 0, 0, 0, 0, 0, 0, 1, 0, 0, 0, 0}), U(1), B(true)});
    one("invert", CLSID_D2D1Invert, {});
    one("grayscale", CLSID_D2D1Grayscale, {});
    one("contrast", CLSID_D2D1Contrast, {F(-0.6f), B(true)});
    one("exposure", CLSID_D2D1Exposure, {F(1)});
    one("sepia", CLSID_D2D1Sepia, {F(0.7f), U(1)});
    one("tempandtint", CLSID_D2D1TemperatureTint, {F(0.7f), F(-0.4f)});
    one("tint", CLSID_D2D1Tint, {A({1, 0.5f, 0.2f, 1}), B(true)});
    one("opacity", CLSID_D2D1Opacity, {F(0.4f)});
    one("lumtoalpha", CLSID_D2D1LuminanceToAlpha, {});
    one("gamma", CLSID_D2D1GammaTransfer,
        {F(1), F(2.2f), F(0), B(false), F(1), F(0.5f), F(0), B(false), F(0.5f), F(1), F(0.2f), B(false), F(1), F(1), F(0), B(true), B(true)});
    one("lineartransfer", CLSID_D2D1LinearTransfer,
        {F(0), F(0.5f), B(false), F(0.2f), F(1), B(false), F(0), F(2), B(false), F(0), F(1), B(true), B(true)});
    one("blur.soft", CLSID_D2D1GaussianBlur, {F(6), U(1), U(0)});
    one("blur.hard", CLSID_D2D1GaussianBlur, {F(6), U(1), U(1)});
    one("transform2d", CLSID_D2D12DAffineTransform, {U(1), U(0), A({0.7f, 0.3f, -0.3f, 0.7f, 20, 0}), F(0)});
    one("border.wrap", CLSID_D2D1Border, {U(1), U(1)});
    two("blend.multiply", CLSID_D2D1Blend, {U(0)});
    two("blend.screen", CLSID_D2D1Blend, {U(1)});
    two("blend.overlay", CLSID_D2D1Blend, {U(10)});
    two("blend.colordodge", CLSID_D2D1Blend, {U(7)});
    two("blend.luminosity", CLSID_D2D1Blend, {U(23)});
    two("composite.sourceover", CLSID_D2D1Composite, {U(0)});
    two("composite.sourcein", CLSID_D2D1Composite, {U(2)});
    two("composite.xor", CLSID_D2D1Composite, {U(8)});
    two("arithmetic", CLSID_D2D1ArithmeticComposite, {A({0, 0.6f, 0.5f, 0.05f}), B(true)});
    two("crossfade", CLSID_D2D1CrossFade, {F(0.3f)});
    two("alphamask", CLSID_D2D1AlphaMask, {});
    Cell("flood", [](auto &v) {
        v.Children().InsertAtTop(Sprite(Eff(make<Effect>(CLSID_D2D1Flood, V{A({0.2f, 0.8f, 0.4f, 0.8f})}, S{}), nullptr)));
    });
    Cell("chain.tint.acrylic", [](auto &v) {
        // blend(color over saturated blur) as acrylic recipes do, on a picture.
        auto blur = make<Effect>(CLSID_D2D1GaussianBlur, V{F(5), U(1), U(1)}, S{Src(L"a")}, std::vector<std::wstring>{}, L"Blur");
        auto sat = make<Effect>(CLSID_D2D1Saturation, V{F(1.8f)}, S{blur.as<E::IGraphicsEffectSource>()});
        auto col = make<Effect>(CLSID_D2D1Flood, V{A({0.1f, 0.1f, 0.4f, 0.5f})}, S{});
        auto comp = make<Effect>(CLSID_D2D1Composite, V{U(0)},
                                 S{sat.as<E::IGraphicsEffectSource>(), col.as<E::IGraphicsEffectSource>()});
        v.Children().InsertAtTop(Sprite(Eff(comp, Pic())));
    });
    Cell("animatable.property", [](auto &v) {
        auto sat = make<Effect>(CLSID_D2D1Saturation, V{F(1)}, S{Src(L"a")}, std::vector<std::wstring>{L"Saturation"}, L"Sat");
        auto b = Eff(sat, Pic(), nullptr, {L"Sat.Saturation"});
        b.Properties().InsertScalar(L"Sat.Saturation", 0.1f);
        v.Children().InsertAtTop(Sprite(b));
    });
    Cell("backdrop.invert", [](auto &v) {
        v.Children().InsertAtTop(Sprite(Pic(), 0, 0, 90, 60));
        auto b = Eff(make<Effect>(CLSID_D2D1Invert, V{}, S{Src(L"a")}), g_c.CreateBackdropBrush());
        v.Children().InsertAtTop(Sprite(b, 40, 20, 80, 60));
    });
    Cell("backdrop.plain", [](auto &v) {
        v.Children().InsertAtTop(Sprite(Pic(), 0, 0, 90, 60));
        auto s = Sprite(g_c.CreateBackdropBrush(), 40, 20, 80, 60);
        v.Children().InsertAtTop(s);
    });
    Cell("backdrop.blur", [](auto &v) {
        v.Children().InsertAtTop(Sprite(Pic(), 0, 0, 90, 60));
        auto b = Eff(make<Effect>(CLSID_D2D1GaussianBlur, V{F(5), U(1), U(1)}, S{Src(L"a")}), g_c.CreateBackdropBrush());
        v.Children().InsertAtTop(Sprite(b, 40, 20, 80, 60));
    });
}

static void Visuals()
{
    using V = std::vector<WF::IInspectable>;
    using S = std::vector<E::IGraphicsEffectSource>;
    auto shadow = [](std::function<void(DropShadow const &)> f) {
        auto s = g_c.CreateDropShadow();
        s.BlurRadius(8);
        s.Offset({8, 8, 0});
        f(s);
        return s;
    };
    auto withShadow = [&](const char *n, CompositionBrush b, std::function<void(DropShadow const &)> f) {
        Cell(n, [=](auto &v) {
            auto s = Sprite(b, 25, 20, 70, 45);
            s.Shadow(shadow(f));
            v.Children().InsertAtTop(s);
        });
    };
    withShadow("shadow.default", Solid(C(230, 60, 40)), [](auto &) {});
    withShadow("shadow.noblur", Solid(C(230, 60, 40)), [](auto &s) { s.BlurRadius(0); });
    withShadow("shadow.color.opacity", Solid(C(230, 60, 40)), [](auto &s) {
        s.Color(C(255, 255, 0));
        s.Opacity(0.6f);
        s.BlurRadius(20);
    });
    withShadow("shadow.mask", g_c.CreateSurfaceBrush(Disc()), [](auto &s) { s.Mask(g_c.CreateSurfaceBrush(Disc())); });
    withShadow("shadow.disc.nomask", g_c.CreateSurfaceBrush(Disc()), [](auto &) {});
    withShadow("shadow.disc.inherit", g_c.CreateSurfaceBrush(Disc()), [](auto &s) {
        s.SourcePolicy(CompositionDropShadowSourcePolicy::InheritFromVisualContent);
    });
    Cell("layer.shadow", [&](auto &v) {
        auto l = g_c.CreateLayerVisual();
        l.Offset({15, 10, 0});
        l.Size({100, 70});
        l.Children().InsertAtTop(Sprite(g_c.CreateSurfaceBrush(Disc()), 0, 0, 50, 50));
        l.Children().InsertAtTop(Sprite(Pic(), 45, 20, 50, 40));
        l.Shadow(shadow([](auto &) {}));
        v.Children().InsertAtTop(l);
    });
    Cell("layer.effect.saturation", [&](auto &v) {
        auto l = g_c.CreateLayerVisual();
        l.Offset({15, 10, 0});
        l.Size({100, 70});
        l.Children().InsertAtTop(Sprite(Pic(), 0, 0, 70, 50));
        l.Children().InsertAtTop(Sprite(Solid(C(230, 60, 40)), 60, 30, 40, 40));
        l.Effect(g_c.CreateEffectFactory(make<Effect>(CLSID_D2D1Saturation, V{F(0)}, S{Src(L"a")})).CreateBrush());
        v.Children().InsertAtTop(l);
    });
    Cell("layer.effect.blur", [&](auto &v) {
        auto l = g_c.CreateLayerVisual();
        l.Offset({15, 10, 0});
        l.Size({100, 70});
        l.Children().InsertAtTop(Sprite(Pic(), 20, 15, 60, 40));
        l.Effect(g_c.CreateEffectFactory(make<Effect>(CLSID_D2D1GaussianBlur, V{F(4), U(1), U(0)}, S{Src(L"a")})).CreateBrush());
        v.Children().InsertAtTop(l);
    });
    Cell("redirect", [&](auto &v) {
        auto src = Sprite(Pic(), 5, 5, 60, 40);
        v.Children().InsertAtTop(src);
        auto r = g_c.CreateRedirectVisual(src);
        r.Offset({70, 45, 0});
        r.Size({60, 40});
        v.Children().InsertAtTop(r);
    });
    auto lit = [](const char *n, std::function<CompositionLight(Visual const &)> f) {
        Cell(n, [f](auto &v) {
            auto s = Sprite(Pic());
            v.Children().InsertAtTop(s);
            auto l = f(s);
            l.Targets().Add(s);
            g_keep.push_back(l);
        });
    };
    lit("light.ambient", [](auto &) { auto l = g_c.CreateAmbientLight(); l.Color(C(128, 255, 128)); return l; });
    lit("light.ambient.intensity", [](auto &) { auto l = g_c.CreateAmbientLight(); l.Intensity(0.4f); return l; });
    lit("light.point", [](auto &v) {
        auto l = g_c.CreatePointLight();
        l.CoordinateSpace(v);
        l.Offset({40, 30, 30});
        return l;
    });
    lit("light.point.attenuation", [](auto &v) {
        auto l = g_c.CreatePointLight();
        l.CoordinateSpace(v);
        l.Offset({40, 30, 30});
        l.Color(C(255, 220, 180));
        l.ConstantAttenuation(1);
        l.LinearAttenuation(0.02f);
        l.QuadraticAttenuation(0.0005f);
        return l;
    });
    lit("light.distant", [](auto &v) {
        auto l = g_c.CreateDistantLight();
        l.CoordinateSpace(v);
        l.Direction({0.5f, 0.2f, -1});
        return l;
    });
    lit("light.spot", [](auto &v) {
        auto l = g_c.CreateSpotLight();
        l.CoordinateSpace(v);
        l.Offset({60, 40, 60});
        l.InnerConeAngleInDegrees(20);
        l.OuterConeAngleInDegrees(50);
        l.OuterConeColor(C(255, 160, 0));
        return l;
    });
    Cell("light.ambient+point", [&](auto &v) {
        auto s = Sprite(Pic());
        v.Children().InsertAtTop(s);
        auto a = g_c.CreateAmbientLight();
        a.Color(C(60, 60, 60));
        a.Targets().Add(s);
        auto p = g_c.CreatePointLight();
        p.CoordinateSpace(s);
        p.Offset({80, 40, 20});
        p.Targets().Add(s);
        g_keep.push_back(a);
        g_keep.push_back(p);
    });
    Cell("projectedshadow", [&](auto &v) {
        auto scene = g_c.CreateProjectedShadow();
        auto wall = Sprite(Solid(C(230, 230, 230)));
        v.Children().InsertAtTop(wall);
        auto caster = Sprite(Solid(C(230, 60, 40)), 35, 25, 60, 40);
        caster.Offset({35, 25, 32});
        v.Children().InsertAtTop(caster);
        scene.BlurRadiusMultiplier(0.5f);
        auto l = g_c.CreateDistantLight();
        l.CoordinateSpace(v);
        l.Direction({0.3f, 0.4f, -1});
        scene.LightSource(l);
        auto c = g_c.CreateProjectedShadowCaster();
        c.CastingVisual(caster);
        scene.Casters().InsertAtTop(c);
        auto r = g_c.CreateProjectedShadowReceiver();
        r.ReceivingVisual(wall);
        scene.Receivers().Add(r);
        g_keep.push_back(scene);
    });
    Cell("visual.compositemode", [&](auto &v) {
        auto s = Sprite(Pic());
        s.CompositeMode(CompositionCompositeMode::MinBlend);
        v.Children().InsertAtTop(s);
    });
    Cell("visual.3d", [&](auto &v) {
        auto s = Sprite(Pic());
        s.CenterPoint({60, 40, 0});
        s.RotationAxis({0, 1, 0});
        s.RotationAngleInDegrees(50);
        v.Children().InsertAtTop(s);
    });
    // A layer visual with a disc and a picture in it, and what f makes of it.
    auto layer = [&](const char *n, std::function<void(LayerVisual const &)> f) {
        Cell(n, [=](auto &v) {
            auto l = g_c.CreateLayerVisual();
            l.Offset({15, 10, 0});
            l.Size({100, 70});
            l.Children().InsertAtTop(Sprite(g_c.CreateSurfaceBrush(Disc()), 0, 0, 50, 50));
            l.Children().InsertAtTop(Sprite(Pic(), 45, 20, 50, 40));
            f(l);
            v.Children().InsertAtTop(l);
        });
    };
    auto gray = [] {
        return g_c.CreateEffectFactory(make<Effect>(CLSID_D2D1Saturation, V{F(0)}, S{Src(L"a")})).CreateBrush();
    };
    auto inherit = [](auto &s) { s.SourcePolicy(CompositionDropShadowSourcePolicy::InheritFromVisualContent); };
    layer("layer.shadow.inherit", [=](auto &l) { l.Shadow(shadow(inherit)); });
    layer("layer.shadow.mask", [=](auto &l) {
        l.Shadow(shadow([](auto &s) { s.Mask(g_c.CreateSurfaceBrush(Disc())); }));
    });
    layer("layer.shadow.opacity", [=](auto &l) {
        l.Shadow(shadow([](auto &s) {
            s.SourcePolicy(CompositionDropShadowSourcePolicy::InheritFromVisualContent);
            s.Opacity(0.4f);
        }));
    });
    layer("layer.shadow.effect", [=](auto &l) {
        l.Effect(gray());
        l.Shadow(shadow([](auto &) {}));
    });
    layer("layer.shadow.effect.inherit", [=](auto &l) {
        l.Effect(gray());
        l.Shadow(shadow(inherit));
    });
    layer("layer.effect.opacity.clip", [=](auto &l) {
        l.Effect(gray());
        l.Opacity(0.5f);
        l.Clip(g_c.CreateInsetClip(10, 10, 30, 20));
    });
    layer("layer.effect.scale", [=](auto &l) {
        l.Effect(gray());
        l.Scale({0.7f, 1.2f, 1});
        l.RotationAngleInDegrees(8);
    });
    layer("layer.children.outside", [=](auto &l) {
        l.Size({60, 40});
        l.Effect(gray());
    });
    Cell("shadow.scale.opacity", [=](auto &v) {
        auto s = Sprite(Solid(C(230, 60, 40)), 25, 15, 35, 25);
        s.Shadow(shadow([](auto &) {}));
        s.Scale({2, 2, 1});
        s.Opacity(0.5f);
        v.Children().InsertAtTop(s);
    });
    Cell("shadow.nobrush", [=](auto &v) {
        auto s = Sprite(nullptr, 25, 20, 70, 45);
        s.Shadow(shadow([](auto &) {}));
        v.Children().InsertAtTop(s);
    });
    Cell("shadow.clip", [=](auto &v) {
        auto s = Sprite(Solid(C(230, 60, 40)), 25, 20, 70, 45);
        s.Shadow(shadow([](auto &) {}));
        s.Clip(g_c.CreateInsetClip(0, 0, -5, 10));
        v.Children().InsertAtTop(s);
    });
    Cell("shadow.small", [=](auto &v) {
        auto s = Sprite(Solid(C(230, 60, 40)), 50, 30, 10, 12);
        s.Shadow(shadow([](auto &d) { d.BlurRadius(24); }));
        v.Children().InsertAtTop(s);
    });
    Cell("redirect.moved", [&](auto &v) {
        auto src = g_c.CreateContainerVisual();
        src.Size({60, 40});
        src.Offset({5, 5, 0});
        src.Opacity(0.6f);
        src.Scale({0.8f, 0.8f, 1});
        src.Children().InsertAtTop(Sprite(Pic(), 10, 5, 60, 40));
        v.Children().InsertAtTop(src);
        auto r = g_c.CreateRedirectVisual(src);
        r.Offset({60, 45, 0});
        r.Size({30, 20});
        v.Children().InsertAtTop(r);
    });
    Cell("redirect.shadow", [&](auto &v) {
        auto src = g_c.CreateLayerVisual();
        src.Size({50, 30});
        src.Offset({10, 5, 0});
        src.Children().InsertAtTop(Sprite(Pic(), 5, 5, 40, 20));
        auto shadow = g_c.CreateDropShadow();
        shadow.BlurRadius(6);
        shadow.Color(C(255, 0, 255));
        src.Shadow(shadow);
        v.Children().InsertAtTop(src);
        auto r = g_c.CreateRedirectVisual(src);
        r.Offset({70, 50, 0});
        r.Size({50, 30});
        v.Children().InsertAtTop(r);
    });
}

static void Lights()
{
    using V = std::vector<WF::IInspectable>;
    using S = std::vector<E::IGraphicsEffectSource>;
    auto point = [](Visual const &space, float3 at) {
        auto l = g_c.CreatePointLight();
        l.CoordinateSpace(space);
        l.Offset(at);
        g_keep.push_back(l);
        return l;
    };
    Color white = C(255, 255, 255), gray = C(180, 180, 180);
    Cell("tree", [=](auto &v) {
        auto p = Sprite(Pic(), 5, 5, 80, 60);
        p.Children().InsertAtTop(Sprite(Solid(white), 50, 30, 60, 50));
        v.Children().InsertAtTop(p);
        point(p, {70, 40, 30}).Targets().Add(p);
    });
    Cell("tree.excluded", [=](auto &v) {
        auto p = Sprite(Pic(), 5, 5, 80, 60);
        auto child = Sprite(Solid(white), 50, 30, 60, 50);
        p.Children().InsertAtTop(child);
        v.Children().InsertAtTop(p);
        auto l = point(p, {70, 40, 30});
        l.Targets().Add(p);
        l.ExclusionsFromTargets().Add(child);
    });
    Cell("three", [=](auto &v) {
        auto s = Sprite(Solid(gray));
        v.Children().InsertAtTop(s);
        float x = 20;
        for (Color c : {C(255, 0, 0), C(0, 255, 0), C(0, 0, 255)})
        {
            auto l = point(s, {x, 50, 20});
            l.Color(c);
            l.Targets().Add(s);
            x += 45;
        }
    });
    Cell("bright", [=](auto &v) {
        auto s = Sprite(Solid(gray));
        v.Children().InsertAtTop(s);
        for (float x : {40.0f, 90.0f})
        {
            auto l = point(s, {x, 50, 40});
            l.Intensity(1.5f);
            l.Targets().Add(s);
        }
    });
    Cell("disabled", [=](auto &v) {
        auto s = Sprite(Pic());
        v.Children().InsertAtTop(s);
        auto l = point(s, {70, 40, 30});
        l.Targets().Add(s);
        l.IsEnabled(false);
    });
    Cell("black", [=](auto &v) {
        auto s = Sprite(Pic());
        v.Children().InsertAtTop(s);
        auto l = g_c.CreateAmbientLight();
        l.Color(C(0, 0, 0));
        l.Targets().Add(s);
        g_keep.push_back(l);
    });
    Cell("space.elsewhere", [=](auto &v) {
        auto s = Sprite(Pic(), 5, 5, 60, 60), other = Sprite(Pic(), 75, 5, 60, 60);
        v.Children().InsertAtTop(s);
        v.Children().InsertAtTop(other);
        point(other, {20, 20, 30}).Targets().Add(s);
    });
    Cell("cutoff", [=](auto &v) {
        auto s = Sprite(Solid(white));
        v.Children().InsertAtTop(s);
        auto l = point(s, {70, 50, 20});
        l.MinAttenuationCutoff(25);
        l.MaxAttenuationCutoff(60);
        l.Targets().Add(s);
    });
    Cell("depth", [=](auto &v) {
        auto s = Sprite(Solid(white));
        s.Offset({5, 5, 25});
        v.Children().InsertAtTop(s);
        point(v, {70, 50, 40}).Targets().Add(s);
    });
    Cell("scaled", [=](auto &v) {
        auto s = Sprite(Solid(white), 10, 10, 40, 30);
        s.Scale({2.5f, 2, 1});
        s.RotationAngleInDegrees(10);
        v.Children().InsertAtTop(s);
        point(s, {20, 15, 10}).Targets().Add(s);
    });
    Cell("turned", [=](auto &v) {
        auto s = Sprite(Solid(white), 10, 10, 120, 80);
        s.CenterPoint({60, 40, 0});
        s.RotationAxis({0, 1, 0});
        s.RotationAngleInDegrees(40);
        v.Children().InsertAtTop(s);
        point(v, {70, 50, 40}).Targets().Add(s);
    });
    Cell("perspective", [=](auto &v) {
        auto p = Sprite(nullptr);
        p.TransformMatrix({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -1 / 200.0f, 0, 0, 0, 1});
        auto s = Sprite(Solid(white), 10, 10, 120, 80);
        s.CenterPoint({60, 40, 0});
        s.RotationAxis({0, 1, 0});
        s.RotationAngleInDegrees(40);
        p.Children().InsertAtTop(s);
        v.Children().InsertAtTop(p);
        point(p, {70, 50, 40}).Targets().Add(s);
    });
    Cell("opacity", [=](auto &v) {
        auto s = Sprite(Pic());
        s.Opacity(0.5f);
        v.Children().InsertAtTop(s);
        point(s, {70, 40, 30}).Targets().Add(s);
    });
    Cell("alpha", [=](auto &v) {
        auto s = Sprite(Solid(C(255, 160, 60, 128)));
        v.Children().InsertAtTop(s);
        point(s, {70, 40, 30}).Targets().Add(s);
    });
    Cell("shape", [=](auto &v) {
        auto g = g_c.CreateEllipseGeometry();
        g.Center({70, 45});
        g.Radius({60, 40});
        auto s = Shape([=](auto &x) { x.FillBrush(Solid(white)); }, g);
        v.Children().InsertAtTop(s);
        point(s, {70, 40, 30}).Targets().Add(s);
    });
    Cell("shadow", [=](auto &v) {
        auto s = Sprite(Solid(white), 25, 20, 70, 45);
        auto d = g_c.CreateDropShadow();
        d.Color(white);
        d.Offset({12, 12, 0});
        s.Shadow(d);
        v.Children().InsertAtTop(s);
        point(s, {70, 40, 20}).Targets().Add(s);
    });
    Cell("spot.slanted", [=](auto &v) {
        auto s = Sprite(Solid(white));
        v.Children().InsertAtTop(s);
        auto l = g_c.CreateSpotLight();
        l.CoordinateSpace(s);
        l.Offset({30, 30, 50});
        l.Direction({0.6f, 0.3f, -1});
        l.InnerConeAngleInDegrees(10);
        l.OuterConeAngleInDegrees(35);
        l.InnerConeColor(C(255, 255, 160));
        l.OuterConeColor(C(255, 60, 0));
        l.InnerConeIntensity(1.2f);
        l.LinearAttenuation(0.3f);
        l.Targets().Add(s);
        g_keep.push_back(l);
    });

    // SceneLightingEffect: the light itself, by its own amounts.
    namespace WE = winrt::Windows::UI::Composition::Effects;
    auto scene = [](float a, float d, float shine, float s, E::IGraphicsEffectSource const &normals = nullptr) {
        WE::SceneLightingEffect e;
        e.AmbientAmount(a);
        e.DiffuseAmount(d);
        e.SpecularShine(shine);
        e.SpecularAmount(s);
        if (normals)
            e.NormalMapSource(normals);
        return e;
    };
    auto normals = [] {
        // A pyramid's: left and right halves lean sideways, a band in the middle faces up.
        auto b = g_c.CreateLinearGradientBrush();
        b.ColorStops().Append(g_c.CreateColorGradientStop(0, C(40, 128, 220)));
        b.ColorStops().Append(g_c.CreateColorGradientStop(0.5f, C(128, 200, 220)));
        b.ColorStops().Append(g_c.CreateColorGradientStop(1, C(215, 128, 220)));
        return b;
    };
    auto brush = [](E::IGraphicsEffect const &e, CompositionBrush const &source = nullptr) {
        auto b = g_c.CreateEffectFactory(e).CreateBrush();
        if (source)
            b.SetSourceParameter(L"a", source);
        return b;
    };
    Cell("scene.unlit", [=](auto &v) { v.Children().InsertAtTop(Sprite(brush(scene(0.5f, 1, 16, 0.5f)))); });
    Cell("scene.ambient", [=](auto &v) {
        auto s = Sprite(brush(scene(0.5f, 1, 16, 0.5f)));
        v.Children().InsertAtTop(s);
        auto l = g_c.CreateAmbientLight();
        l.Color(C(255, 200, 100));
        l.Targets().Add(s);
        g_keep.push_back(l);
    });
    Cell("scene.point", [=](auto &v) {
        auto s = Sprite(brush(scene(0, 0.7f, 30, 0.6f)));
        v.Children().InsertAtTop(s);
        point(s, {70, 40, 20}).Targets().Add(s);
    });
    Cell("scene.normals", [=](auto &v) {
        auto s = Sprite(brush(scene(0, 0.7f, 30, 0.6f, Src(L"a")), normals()));
        v.Children().InsertAtTop(s);
        point(s, {70, 40, 20}).Targets().Add(s);
    });
    Cell("scene.physical", [=](auto &v) {
        auto e = scene(0, 0.7f, 30, 0.6f, Src(L"a"));
        e.ReflectanceModel(WE::SceneLightingEffectReflectanceModel::PhysicallyBasedBlinnPhong);
        auto s = Sprite(brush(e, normals()));
        v.Children().InsertAtTop(s);
        point(s, {70, 40, 20}).Targets().Add(s);
    });
    // XAML's reveal brushes: the light added to a picture.
    E::IGraphicsEffectSource glow = scene(0, 0.5f, 16, 0.3f);
    Cell("scene.reveal", [=](ContainerVisual const &v) {
        auto s = Sprite(brush(make<Effect>(CLSID_D2D1ArithmeticComposite, V{A({0, 1, 1, 0}), B(false)}, S{Src(L"a"), glow}),
                              Pic()));
        v.Children().InsertAtTop(s);
        point(s, {70, 40, 20}).Targets().Add(s);
    });
    Cell("scene.scaled", [=](auto &v) {
        auto s = Sprite(brush(scene(0, 0.7f, 30, 0.6f, Src(L"a")), normals()), 10, 10, 40, 30);
        s.Scale({2.5f, 2, 1});
        s.RotationAngleInDegrees(10);
        v.Children().InsertAtTop(s);
        point(s, {20, 15, 10}).Targets().Add(s);
    });
}

static void Animations()
{
    // Every cell a bar whose x the animation drives, held at a progress by its controller.
    auto bar = [](ContainerVisual const &v, float y, KeyFrameAnimation const &a, float p) {
        auto s = Sprite(Solid(C(230, 60, 40)), 0, y, 12, 9);
        v.Children().InsertAtTop(s);
        s.StartAnimation(L"Offset.X", a);
        auto c = s.TryGetAnimationController(L"Offset.X");
        c.Pause();
        c.Progress(p);
        g_keep.push_back(c);
    };
    auto eased = [&](const char *n, std::function<CompositionEasingFunction()> e) {
        Cell(n, [&, e](auto &v) {
            for (int i = 0; i < 9; ++i)
            {
                auto a = g_c.CreateScalarKeyFrameAnimation();
                a.Duration(std::chrono::seconds(4));
                a.InsertKeyFrame(0, 10);
                if (e)
                    a.InsertKeyFrame(1, 110, e());
                else
                    a.InsertKeyFrame(1, 110);
                bar(v, 5 + i * 10.0f, a, i / 8.0f);
            }
        });
    };
    eased("ease.default", nullptr);
    eased("ease.linear", [] { return g_c.CreateLinearEasingFunction(); });
    eased("ease.cubic", [] { return g_c.CreateCubicBezierEasingFunction({.8f, 0}, {.2f, 1}); });
    eased("ease.step5", [] { return g_c.CreateStepEasingFunction(5); });
    eased("ease.step.final", [] {
        auto s = g_c.CreateStepEasingFunction(4);
        s.IsFinalStepSingleFrame(true);
        s.IsInitialStepSingleFrame(true);
        return s;
    });
    eased("ease.step.range", [] {
        auto s = g_c.CreateStepEasingFunction(6);
        s.InitialStep(1);
        s.FinalStep(4);
        return s;
    });
    auto dir = [&](const char *n, AnimationDirection d, float speed) {
        Cell(n, [&, d, speed](auto &v) {
            for (int i = 0; i < 9; ++i)
            {
                auto a = g_c.CreateScalarKeyFrameAnimation();
                a.Duration(std::chrono::seconds(4));
                a.Direction(d);
                a.InsertKeyFrame(0, 10, g_c.CreateLinearEasingFunction());
                a.InsertKeyFrame(.3f, 90, g_c.CreateLinearEasingFunction());
                a.InsertKeyFrame(1, 110, g_c.CreateLinearEasingFunction());
                bar(v, 5 + i * 10.0f, a, i / 8.0f);
            }
        });
    };
    dir("dir.normal", AnimationDirection::Normal, 1);
    dir("dir.reverse", AnimationDirection::Reverse, 1);
    dir("dir.alternate", AnimationDirection::Alternate, 1);
    dir("dir.alternatereverse", AnimationDirection::AlternateReverse, 1);
    Cell("color.keyframes", [&](auto &v) {
        for (int i = 0; i < 9; ++i)
        {
            auto a = g_c.CreateColorKeyFrameAnimation();
            a.Duration(std::chrono::seconds(4));
            a.InterpolationColorSpace(i & 1 ? CompositionColorSpace::Hsl : CompositionColorSpace::Rgb);
            a.InsertKeyFrame(0, C(255, 0, 0));
            a.InsertKeyFrame(1, C(0, 0, 255));
            auto b = g_c.CreateColorBrush();
            v.Children().InsertAtTop(Sprite(b, 5, 5 + i * 10.0f, 130, 9));
            b.StartAnimation(L"Color", a);
            auto c = b.TryGetAnimationController(L"Color");
            c.Pause();
            c.Progress(i / 8.0f);
            g_keep.push_back(c);
        }
    });
    Cell("path.keyframes", [&](auto &v) {
        for (int i = 0; i < 5; ++i)
        {
            auto g = g_c.CreatePathGeometry(Star(20));
            auto s = Shape([](auto &s) { s.FillBrush(Solid(C(60, 200, 90))); }, g);
            s.Offset({5 + i * 26.0f, 25, 0});
            v.Children().InsertAtTop(s);
            auto a = g_c.CreatePathKeyFrameAnimation();
            a.Duration(std::chrono::seconds(4));
            a.InsertKeyFrame(0, Star(8), g_c.CreateLinearEasingFunction());
            a.InsertKeyFrame(1, Star(24), g_c.CreateLinearEasingFunction());
            g.StartAnimation(L"Path", a);
            auto c = g.TryGetAnimationController(L"Path");
            c.Pause();
            c.Progress(i / 4.0f);
            g_keep.push_back(c);
        }
    });
    // Every property of a visual's transform, set by an expression.
    Cell("expression.transform", [&](auto &v) {
        auto p = g_c.CreatePropertySet();
        p.InsertScalar(L"a", 1);
        g_keep.push_back(p);
        auto bind = [p](CompositionObject const &o, hstring property, hstring e) {
            auto x = g_c.CreateExpressionAnimation(e);
            x.SetReferenceParameter(L"p", p);
            o.StartAnimation(property, x);
        };
        auto one = [&](float x, hstring property, hstring e, bool fCenter = true) {
            auto s = Sprite(Pic(), x, 5, 22, 40);
            if (fCenter)
                s.CenterPoint({11, 20, 0});
            v.Children().InsertAtTop(s);
            bind(s, property, e);
            return s;
        };
        one(5, L"Scale", L"Vector3(p.a * 0.5, p.a * 1.5, 1)");
        one(30, L"RotationAngle", L"p.a * 0.5");
        one(55, L"RotationAngleInDegrees", L"p.a * 30");
        one(80, L"Orientation", L"Quaternion.CreateFromAxisAngle(Vector3(0, 0, 1), p.a)");
        one(105, L"AnchorPoint", L"Vector2(0, -p.a)", false);
        auto s = one(5, L"CenterPoint", L"Vector3(p.a * 11, 0, 0)", false);
        s.Offset({5, 60, 0});
        s.RotationAngleInDegrees(45);
        s = one(50, L"RotationAxis", L"Vector3(0, p.a, 0)");
        s.Offset({50, 60, 0});
        s.RotationAngleInDegrees(60);
        s = one(80, L"TransformMatrix", L"Matrix4x4(1, 0.3 * p.a, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1)", false);
        s.Offset({80, 55, 0});
    });
    Cell("expression.brushes", [&](auto &v) {
        auto p = g_c.CreatePropertySet();
        p.InsertScalar(L"a", 1);
        g_keep.push_back(p);
        auto bind = [p](CompositionObject const &o, hstring property, hstring e) {
            auto x = g_c.CreateExpressionAnimation(e);
            x.SetReferenceParameter(L"p", p);
            o.StartAnimation(property, x);
        };
        auto b = g_c.CreateSurfaceBrush(Picture());
        b.Stretch(CompositionStretch::None);
        bind(b, L"HorizontalAlignmentRatio", L"p.a");
        bind(b, L"VerticalAlignmentRatio", L"p.a * 0");
        v.Children().InsertAtTop(Sprite(b, 5, 5, 60, 40));
        auto n = g_c.CreateNineGridBrush();
        n.Source(Pic());
        bind(n, L"LeftInset", L"p.a * 20");
        bind(n, L"BottomInset", L"p.a * 10");
        v.Children().InsertAtTop(Sprite(n, 70, 5, 65, 40));
        auto t = g_c.CreateSurfaceBrush(Picture());
        bind(t, L"Scale", L"Vector2(p.a * 0.5, 1)");
        bind(t, L"Offset", L"Vector2(p.a * 10, 5)");
        v.Children().InsertAtTop(Sprite(t, 5, 50, 60, 45));
        auto r = g_c.CreateRectangleGeometry();
        r.Size({60, 40});
        bind(r, L"TrimEnd", L"p.a * 0.6");
        bind(r, L"Offset", L"Vector2(p.a * 2, 2)");
        auto h = Shape([](auto &s) { s.StrokeBrush(Solid(C(60, 200, 90))); s.StrokeThickness(4); }, r);
        h.Offset({70, 50, 0});
        v.Children().InsertAtTop(h);
    });
    // Moving ones, for a sheet of frames: they start 1.7 s after the page, and repeat every 3 s.
    auto moving = [](const char *n, std::function<CompositionAnimation()> f, hstring prop = L"Offset.X") {
        Cell(n, [f, prop](auto &v) {
            auto s = Sprite(Solid(C(60, 200, 90)), 10, 35, 30, 30);
            v.Children().InsertAtTop(s);
            s.StartAnimation(prop, f());
        });
    };
    using namespace std::chrono_literals;
    moving("spring.scalar", [] {
        auto a = g_c.CreateSpringScalarAnimation();
        a.FinalValue(90);
        a.InitialValue(10);
        a.DampingRatio(0.3f);
        a.Period(200ms);
        a.DelayTime(1700ms);
        return a;
    });
    moving("spring.vector3", [] {
        auto a = g_c.CreateSpringVector3Animation();
        a.FinalValue(float3{90, 60, 0});
        a.DampingRatio(0.5f);
        a.Period(300ms);
        a.DelayTime(1700ms);
        return a;
    }, L"Offset");
    moving("bounce.scalar", [] {
        auto a = g_c.CreateBounceScalarAnimation();
        a.FinalValue(100);
        a.Acceleration(400);
        a.Restitution(0.6f);
        a.DelayTime(1700ms);
        return a;
    });
    // Between small values, where the steps and tolerances of the motion show: 200 times as large on the page.
    auto tiny = [](const char *n, std::function<ScalarNaturalMotionAnimation()> f) {
        Cell(n, [f](auto &v) {
            auto p = g_c.CreateContainerVisual();
            p.Scale({200, 200, 1});
            auto s = Sprite(Solid(C(60, 200, 90)), 0.1f, 0.2f, 0.1f, 0.1f);
            p.Children().InsertAtTop(s);
            v.Children().InsertAtTop(p);
            auto a = f();
            a.InitialValue(0.1f);
            a.FinalValue(0.5f);
            a.DelayTime(1700ms);
            s.StartAnimation(L"Offset.X", a);
        });
    };
    tiny("bounce.small", [] {
        auto a = g_c.CreateBounceScalarAnimation();
        a.Acceleration(2);
        a.Restitution(0.5f);
        return a;
    });
    tiny("bounce.small.slow", [] {
        auto a = g_c.CreateBounceScalarAnimation();
        a.Acceleration(0.045f);
        a.Restitution(0.5f);
        return a;
    });
    tiny("bounce.small.high", [] {
        auto a = g_c.CreateBounceScalarAnimation();
        a.Acceleration(0.05f);
        a.Restitution(0.8f);
        return a;
    });
    tiny("spring.small", [] {
        auto a = g_c.CreateSpringScalarAnimation();
        a.DampingRatio(0.3f);
        a.Period(100ms);
        return a;
    });
    moving("keyframe.iterations.fraction", [] {
        auto a = g_c.CreateScalarKeyFrameAnimation();
        a.Duration(1s);
        a.DelayTime(1700ms);
        a.IterationCount(2);
        a.Direction(AnimationDirection::Alternate);
        a.InsertKeyFrame(0, 10, g_c.CreateLinearEasingFunction());
        a.InsertKeyFrame(1, 100, g_c.CreateLinearEasingFunction());
        return a;
    });
    moving("keyframe.delay.initialvalue", [] {
        auto a = g_c.CreateScalarKeyFrameAnimation();
        a.Duration(1s);
        a.DelayTime(2700ms);
        a.DelayBehavior(AnimationDelayBehavior::SetInitialValueBeforeDelay);
        a.InsertKeyFrame(0, 60, g_c.CreateLinearEasingFunction());
        a.InsertKeyFrame(1, 100, g_c.CreateLinearEasingFunction());
        return a;
    });
    // Expressions evaluated once, when the animation starts: natural animations' values (they come to rest at once), and
    // a keyframe's.
    Cell("expression.initial", [&](auto &v) {
        auto p = g_c.CreatePropertySet();
        p.InsertScalar(L"a", 1);
        g_keep.push_back(p);
        auto natural = [&](float y, wchar_t const *value, wchar_t const *e, float x) {
            auto a = g_c.CreateSpringScalarAnimation();
            a.DampingRatio(1);
            a.Period(50ms);
            a.FinalValue(20);
            a.SetReferenceParameter(L"p", p);
            a.InitialValueExpressions().Insert(value, e);
            auto s = Sprite(Solid(C(60, 200, 90)), x, y, 12, 9);
            v.Children().InsertAtTop(s);
            s.StartAnimation(L"Offset.X", a);
        };
        natural(5, L"FinalValue", L"this.StartingValue + 40", 10);
        natural(17, L"FinalValue", L"p.a * 90", 10);
        natural(29, L"FinalValue", L"this.Target.Size.X * 5", 10);
        natural(41, L"InitialValue", L"p.a * 90", 10);
        for (int i = 0; i < 4; ++i)
        {
            auto a = g_c.CreateScalarKeyFrameAnimation();
            a.Duration(4s);
            a.SetReferenceParameter(L"p", p);
            a.InsertExpressionKeyFrame(0, L"this.StartingValue + p.a * 10", g_c.CreateLinearEasingFunction());
            a.InsertExpressionKeyFrame(1, L"this.StartingValue + 100", g_c.CreateLinearEasingFunction());
            auto s = Sprite(Solid(C(230, 60, 40)), 10, 53 + i * 11.0f, 12, 9);
            v.Children().InsertAtTop(s);
            s.StartAnimation(L"Offset.X", a);
            auto c = s.TryGetAnimationController(L"Offset.X");
            c.Pause();
            c.Progress(i / 3.0f);
            g_keep.push_back(c);
        }
    });
}

// ---------------------------------------------------------------------------------------------------------------------
// Page 7: interaction trackers without a user's input. A square follows each one's position and scale; its owner logs
// what it is told: every state, and the last values of each.

namespace WI = winrt::Windows::UI::Composition::Interactions;

struct Owner : implements<Owner, WI::IInteractionTrackerOwner>
{
    std::string m_name, m_values;
    int m_cValues = 0;
    bool m_fExact = false;
    explicit Owner(const char *name) : m_name(name) {}
    void Log(const char *what)
    {
        if (m_cValues)
            g_log += m_name + " values " + m_values + "\n";
        m_cValues = 0;
        g_log += m_name + " " + what + "\n";
    }
    static std::string V(float3 v) { char sz[64]; sprintf_s(sz, "(%.2f %.2f)", v.x, v.y); return sz; }
    static std::string S(float s) { char sz[64]; sprintf_s(sz, "%.3f", s); return sz; }
    // Whether the state is that of a tracker it is bound to.
    template <typename T> static const char *B(T const &a) { return a.IsFromBinding() ? " bound" : ""; }
    void CustomAnimationStateEntered(WI::InteractionTracker const &, WI::InteractionTrackerCustomAnimationStateEnteredArgs const &a)
    {
        Log(("custom " + std::to_string(a.RequestId()) + B(a)).c_str());
    }
    void IdleStateEntered(WI::InteractionTracker const &, WI::InteractionTrackerIdleStateEnteredArgs const &a)
    {
        Log(("idle " + std::to_string(a.RequestId()) + B(a)).c_str());
    }
    void InertiaStateEntered(WI::InteractionTracker const &, WI::InteractionTrackerInertiaStateEnteredArgs const &a)
    {
        std::string s = "inertia " + std::to_string(a.RequestId()) + " velocity " + V(a.PositionVelocityInPixelsPerSecond()) + " " +
                        S(a.ScaleVelocityInPercentPerSecond()) + " natural " + V(a.NaturalRestingPosition()) + " " +
                        S(a.NaturalRestingScale()) + " modified ";
        s += a.ModifiedRestingPosition() ? V(a.ModifiedRestingPosition().Value()) : "none";
        s += " " + (a.ModifiedRestingScale() ? S(a.ModifiedRestingScale().Value()) : std::string("none")) + B(a);
        Log(s.c_str());
    }
    void InteractingStateEntered(WI::InteractionTracker const &, WI::InteractionTrackerInteractingStateEnteredArgs const &a)
    {
        Log(("interacting " + std::to_string(a.RequestId()) + B(a)).c_str());
    }
    void RequestIgnored(WI::InteractionTracker const &, WI::InteractionTrackerRequestIgnoredArgs const &a)
    {
        Log(("ignored " + std::to_string(a.RequestId())).c_str());
    }
    void ValuesChanged(WI::InteractionTracker const &, WI::InteractionTrackerValuesChangedArgs const &a)
    {
        ++m_cValues;
        m_values = std::to_string(a.RequestId()) + " " + V(a.Position()) + " " + S(a.Scale());
        char sz[128];
        if (m_fExact)
            sprintf_s(sz, "%.3f %.3f", a.Position().x - 1000, a.Position().y - 1000), m_values = sz;
    }
};

static void Trackers()
{
    using WI::InteractionTracker;
    using namespace std::chrono_literals;
    // The square at 10 + x, 10 + y, 20 across at a scale of 1; the limits (0, 0) to max.
    auto cell = [](const char *n, float3 max, std::function<void(InteractionTracker const &)> set,
                   std::function<void(InteractionTracker const &)> start, DWORD ms2 = 0,
                   std::function<void(InteractionTracker const &)> second = nullptr) {
        Cell(n, [=](auto &v) {
            auto owner = make_self<Owner>(n);
            g_ends.push_back([owner] { if (owner->m_cValues) owner->Log("end"); });
            auto t = InteractionTracker::CreateWithOwner(g_c, owner.as<WI::IInteractionTrackerOwner>());
            t.MaxPosition(max);
            t.MinScale(0.5f);
            t.MaxScale(4);
            if (set)
                set(t);
            auto s = Sprite(Solid(C(60, 200, 90)), 10, 10, 20, 20);
            v.Children().InsertAtTop(s);
            auto a = g_c.CreateExpressionAnimation(L"Vector3(10 + t.Position.X, 10 + t.Position.Y, 0)");
            a.SetReferenceParameter(L"t", t);
            s.StartAnimation(L"Offset", a);
            auto b = g_c.CreateExpressionAnimation(L"Vector3(t.Scale, t.Scale, 1)");
            b.SetReferenceParameter(L"t", t);
            s.StartAnimation(L"Scale", b);
            g_keep.push_back(t);
            if (start)
                g_steps.push_back({200, [=] { start(t); }});
            if (second)
                g_steps.push_back({ms2, [=] { second(t); }});
        });
    };
    const float3 small3{100, 60, 0}, large3{5000, 5000, 0};
    cell("tracker.position", small3, nullptr, [](auto &t) { t.TryUpdatePosition({60, 20, 0}); });
    cell("tracker.position.past", small3, nullptr, [](auto &t) { t.TryUpdatePosition({160, -20, 0}); });
    cell("tracker.position.by", small3, nullptr, [](auto &t) { t.TryUpdatePositionBy({30, 20, 0}); }, 800,
         [](auto &t) { t.TryUpdatePositionBy({40, 5, 0}); });
    cell("tracker.position.unclamped", small3, nullptr, [](auto &t) {
        t.TryUpdatePosition({110, 20, 0}, WI::InteractionTrackerClampingOption::Disabled); });
    cell("tracker.scale", small3, nullptr, [](auto &t) { t.TryUpdateScale(2, {10, 10, 0}); }, 800,
         [](auto &t) { t.TryUpdateScale(9, {0, 0, 0}); });
    cell("tracker.impulse", large3, nullptr, [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({250, 100, 0}); });
    cell("tracker.impulse.decay", large3, [](auto &t) { t.PositionInertiaDecayRate(float3{0.5f, 0.99f, 0}); },
         [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({60, 200, 0}); });
    cell("tracker.impulse.boundary", small3, nullptr, [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({1000, 100, 0}); });
    cell("tracker.impulse.again", large3, nullptr, [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({100, 0, 0}); }, 600,
         [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({100, 100, 0}); });
    cell("tracker.impulse.then.request", large3, nullptr,
         [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({200, 0, 0}); }, 600,
         [](auto &t) { t.TryUpdatePosition({20, 40, 0}); });
    cell("tracker.scale.impulse", large3, [](auto &t) { t.TryUpdatePosition({20, 10, 0}); },
         [](auto &t) { t.TryUpdateScaleWithAdditionalVelocity(3, {10, 10, 0}); });
    cell("tracker.scale.impulse.boundary", large3, [](auto &t) { t.ScaleInertiaDecayRate(0.5f); },
         [](auto &t) { t.TryUpdateScaleWithAdditionalVelocity(8, {0, 0, 0}); });
    auto position = [](float3 to) {
        auto a = g_c.CreateVector3KeyFrameAnimation();
        a.Duration(1s);
        a.InsertKeyFrame(1, to, g_c.CreateLinearEasingFunction());
        return a;
    };
    auto scale = [](float to) {
        auto a = g_c.CreateScalarKeyFrameAnimation();
        a.Duration(1s);
        a.InsertKeyFrame(1, to, g_c.CreateLinearEasingFunction());
        return a;
    };
    cell("tracker.animation", small3, nullptr, [=](auto &t) { t.TryUpdatePositionWithAnimation(position({80, 40, 0})); });
    cell("tracker.animation.past", small3, nullptr,
         [=](auto &t) { t.TryUpdatePositionWithAnimation(position({80, 90, 0})); });
    cell("tracker.animation.stopped", small3, nullptr,
         [=](auto &t) { t.TryUpdatePositionWithAnimation(position({80, 40, 0})); }, 700,
         [](auto &t) { t.TryUpdatePosition({10, 50, 0}); });
    cell("tracker.animation.scale", large3, nullptr,
         [=](auto &t) { t.TryUpdateScaleWithAnimation(scale(3), {5, 5, 0}); });
    cell("tracker.animation.both", large3, nullptr, [=](auto &t) {
        t.TryUpdatePositionWithAnimation(position({80, 40, 0}));
        t.TryUpdateScaleWithAnimation(scale(2), {5, 5, 0}); });
    cell("tracker.animation.spring", small3, nullptr, [](auto &t) {
        auto a = g_c.CreateSpringVector3Animation();
        a.FinalValue(float3{70, 30, 0});
        a.DampingRatio(0.4f);
        a.Period(150ms);
        t.TryUpdatePositionWithAnimation(a); });
    // Inertia modifiers.
    auto resting = [](hstring condition, hstring value) {
        auto m = WI::InteractionTrackerInertiaRestingValue::Create(g_c);
        m.Condition(g_c.CreateExpressionAnimation(condition));
        m.RestingValue(g_c.CreateExpressionAnimation(value));
        return m;
    };
    cell("tracker.snap", large3, [=](auto &t) {
        t.ConfigurePositionXInertiaModifiers({
            resting(L"this.Target.NaturalRestingPosition.X < 20", L"0"),
            resting(L"this.Target.NaturalRestingPosition.X < 60", L"40"),
            resting(L"true", L"80")}); },
         [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({150, 100, 0}); }, 1500,
         [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({120, 0, 0}); });
    cell("tracker.snap.none", large3, [=](auto &t) {
        t.ConfigurePositionXInertiaModifiers({resting(L"false", L"0")}); },
         [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({150, 100, 0}); });
    cell("tracker.snap.scale", large3, [=](auto &t) {
        t.ConfigureScaleInertiaModifiers({resting(L"true", L"2")}); },
         [](auto &t) { t.TryUpdateScaleWithAdditionalVelocity(5, {0, 0, 0}); });
    cell("tracker.motion", small3, [](auto &t) {
        auto m = WI::InteractionTrackerInertiaMotion::Create(g_c);
        m.Condition(g_c.CreateExpressionAnimation(L"true"));
        m.Motion(g_c.CreateExpressionAnimation(L"(60 - this.Target.Position.X) * 40 - this.Target.PositionVelocityInPixelsPerSecond.X * 6"));
        t.ConfigurePositionXInertiaModifiers({m}); },
         [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({200, 0, 0}); });
    cell("tracker.natural", small3, [](auto &t) {
        auto m = WI::InteractionTrackerInertiaNaturalMotion::Create(g_c);
        m.Condition(g_c.CreateExpressionAnimation(L"true"));
        auto a = g_c.CreateSpringScalarAnimation();
        a.FinalValue(70);
        a.DampingRatio(0.3f);
        a.Period(150ms);
        m.NaturalMotion(a);
        t.ConfigurePositionXInertiaModifiers({m}); },
         [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({300, 0, 0}); });
    cell("tracker.natural.vector2", small3, [](auto &t) {
        auto m = WI::InteractionTrackerVector2InertiaNaturalMotion::Create(g_c);
        m.Condition(g_c.CreateExpressionAnimation(L"true"));
        auto a = g_c.CreateSpringVector2Animation();
        a.FinalValue(float2{70, 40});
        a.DampingRatio(0.4f);
        a.Period(150ms);
        m.NaturalMotion(a);
        t.ConfigureVector2PositionInertiaModifiers({m}); },
         [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({300, 100, 0}); });
    // What changes while it moves.
    cell("tracker.limit.shrinks", large3, nullptr, [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({250, 0, 0}); },
         700, [](auto &t) { t.MaxPosition({30, 30, 0}); });
    cell("tracker.limit.expression", small3, [](auto &t) {
        auto a = g_c.CreateExpressionAnimation(L"Vector3(40 * t.Scale, 30, 0)");
        a.SetReferenceParameter(L"t", t);
        t.StartAnimation(L"MaxPosition", a); },
         [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({250, 200, 0}); }, 1300,
         [](auto &t) { t.TryUpdateScale(2, {0, 0, 0}); });
    cell("tracker.shift", large3, [](auto &t) { t.TryUpdatePosition({30, 30, 0}); },
         [](auto &t) { t.AdjustPositionXIfGreaterThanThreshold(25, 20); t.AdjustPositionYIfGreaterThanThreshold(25, 50); });
    // A source, without input.
    cell("tracker.source", small3, [](auto &t) {
        auto w = g_c.CreateSpriteVisual();
        w.Size({100, 100});
        auto s = WI::VisualInteractionSource::Create(w);
        s.PositionXSourceMode(WI::InteractionSourceMode::EnabledWithInertia);
        t.InteractionSources().Add(s);
        g_keep.push_back(s); },
         [](auto &t) { t.TryUpdatePositionWithAdditionalVelocity({250, 0, 0}); });
    // Two trackers bound to each other: the green square's and the orange one's. Steps at 100 ms, 200 (bound), 400 and ms2.
    typedef std::function<void(InteractionTracker const &, InteractionTracker const &)> Two;
    auto bound = [](const char *n, WI::InteractionBindingAxisModes axes, Two before, Two after, DWORD ms2 = 0,
                    Two second = nullptr) {
        Cell(n, [=](auto &v) {
            InteractionTracker rg[2] = {nullptr, nullptr};
            for (int i = 0; i < 2; ++i)
            {
                auto owner = make_self<Owner>((std::string(n) + (i ? "/b" : "/a")).c_str());
                g_ends.push_back([owner] { if (owner->m_cValues) owner->Log("end"); });
                auto t = rg[i] = InteractionTracker::CreateWithOwner(g_c, owner.as<WI::IInteractionTrackerOwner>());
                t.MaxPosition(i ? float3{90, 40, 0} : float3{100, 60, 0});
                t.MinScale(0.5f);
                t.MaxScale(4);
                auto s = Sprite(Solid(i ? C(230, 120, 40) : C(60, 200, 90)), 10, 10, 20, 20);
                v.Children().InsertAtTop(s);
                auto a = g_c.CreateExpressionAnimation(i ? L"Vector3(10 + t.Position.X, 55 + t.Position.Y, 0)"
                                                         : L"Vector3(10 + t.Position.X, 10 + t.Position.Y, 0)");
                a.SetReferenceParameter(L"t", t);
                s.StartAnimation(L"Offset", a);
                auto b = g_c.CreateExpressionAnimation(L"Vector3(t.Scale, t.Scale, 1)");
                b.SetReferenceParameter(L"t", t);
                s.StartAnimation(L"Scale", b);
                g_keep.push_back(t);
            }
            const InteractionTracker x = rg[0], y = rg[1];
            if (before)
                g_steps.push_back({100, [=] { before(x, y); }});
            g_steps.push_back({200, [=] { InteractionTracker::SetBindingMode(x, y, axes); }});
            if (after)
                g_steps.push_back({400, [=] { after(x, y); }});
            if (second)
                g_steps.push_back({ms2, [=] { second(x, y); }});
        });
    };
    using Axes = WI::InteractionBindingAxisModes;
    const Axes all = Axes::PositionX | Axes::PositionY | Axes::Scale;
    auto unbind = [](auto &x, auto &y) { InteractionTracker::SetBindingMode(x, y, Axes::None); };
    bound("bind.request", Axes::PositionX, [](auto &x, auto &y) { x.TryUpdatePosition({20, 5, 0}); y.TryUpdatePosition({60, 9, 0}); },
          [](auto &x, auto &) { x.TryUpdatePosition({40, 20, 0}); }, 1000,
          [](auto &, auto &y) { y.TryUpdatePosition({70, 2, 0}); });
    bound("bind.scale", all, nullptr, [](auto &x, auto &) { x.TryUpdateScale(2, {10, 10, 0}); }, 1000,
          [](auto &, auto &y) { y.TryUpdateScale(1.5f, {0, 0, 0}); });
    bound("bind.impulse", Axes::PositionX, [](auto &, auto &y) { y.TryUpdatePosition({0, 20, 0}); },
          [](auto &x, auto &) { x.TryUpdatePositionWithAdditionalVelocity({150, 60, 0}); });
    bound("bind.impulse.past", all, nullptr,
          [](auto &x, auto &) { x.TryUpdatePositionWithAdditionalVelocity({900, 50, 0}); });
    bound("bind.impulse.other", all, nullptr,
          [](auto &x, auto &) { x.TryUpdatePositionWithAdditionalVelocity({150, 60, 0}); }, 800,
          [](auto &, auto &y) { y.TryUpdatePositionWithAdditionalVelocity({-120, 0, 0}); });
    bound("bind.scale.impulse", all, nullptr,
          [](auto &x, auto &) { x.TryUpdateScaleWithAdditionalVelocity(3, {0, 0, 0}); });
    bound("bind.animation", all, nullptr,
          [=](auto &x, auto &) { x.TryUpdatePositionWithAnimation(position({80, 30, 0})); });
    bound("bind.animation.other", all, nullptr,
          [=](auto &x, auto &) { x.TryUpdatePositionWithAnimation(position({80, 30, 0})); }, 900,
          [=](auto &, auto &y) { y.TryUpdateScaleWithAnimation(scale(2), {0, 0, 0}); });
    bound("bind.moving", all, [](auto &x, auto &) { x.TryUpdatePositionWithAdditionalVelocity({150, 40, 0}); }, nullptr);
    bound("bind.moving.second", all, [](auto &, auto &y) { y.TryUpdatePositionWithAdditionalVelocity({150, 40, 0}); }, nullptr);
    bound("bind.moving.second.animation", all,
          [=](auto &, auto &y) { y.TryUpdatePositionWithAnimation(position({80, 30, 0})); }, nullptr);
    bound("bind.ends", all, nullptr, [](auto &x, auto &) { x.TryUpdatePositionWithAdditionalVelocity({150, 40, 0}); },
          800, unbind);
    bound("bind.ends.second", all, nullptr, [](auto &, auto &y) { y.TryUpdatePositionWithAdditionalVelocity({150, 30, 0}); },
          800, unbind);
    bound("bind.ends.animation", all, nullptr, [=](auto &, auto &y) { y.TryUpdatePositionWithAnimation(position({80, 30, 0})); },
          800, unbind);
    bound("bind.limits", all, [](auto &x, auto &) { x.TryUpdatePosition({80, 50, 0}); },
          [](auto &x, auto &) { x.MaxPosition({30, 60, 0}); }, 1000, unbind);
    // One more bound to the second only, on x: it follows through it.
    bound("bind.three", Axes::PositionX, [](auto &, auto &y) {
        auto z = InteractionTracker::Create(g_c);
        z.MaxPosition({100, 100, 0});
        InteractionTracker::SetBindingMode(y, z, Axes::PositionX);
        g_keep.push_back(z); },
          [](auto &x, auto &) { x.TryUpdatePositionWithAdditionalVelocity({150, 60, 0}); });
}

// Every function and operator of the expression language, by its value: a tracker's position is an expression, and the
// tracker tells it as floats. Only the log counts.
static void Expressions()
{
    // The value's channels, two an expression; "V." is the value.
    struct Row { const wchar_t *e; const wchar_t *channels; };
    static const wchar_t v1[] = L"", v2[] = L"XY", v3[] = L"XYZ", v4[] = L"XYZW", quat[] = L"q", m32[] = L"12", m44[] = L"16";
    static const Row rows[] = {
        {L"p.a + p.b", v1}, {L"p.a - p.b", v1}, {L"p.a * p.b", v1}, {L"p.a / p.b", v1}, {L"p.a % p.b", v1}, {L"-p.b", v1},
        {L"Mod(p.n, p.b)", v1}, {L"Abs(p.n)", v1}, {L"Min(p.a, p.b)", v1}, {L"Max(p.a, p.b)", v1}, {L"Clamp(p.n, p.b, p.a)", v1},
        {L"Lerp(p.a, p.n, p.b)", v1}, {L"Lerp(p.a, p.n, 2)", v1}, {L"Pow(p.d, p.b)", v1}, {L"Pow(p.n, 2)", v1}, {L"Square(p.n)", v1},
        {L"Sqrt(p.d)", v1}, {L"Sin(p.d)", v1}, {L"Cos(p.d)", v1}, {L"Tan(p.d)", v1}, {L"Asin(p.b)", v1}, {L"Acos(p.b)", v1}, {L"Atan(p.d)", v1},
        {L"Ceil(p.n)", v1}, {L"Floor(p.n)", v1}, {L"Round(p.n)", v1}, {L"Round(p.a * 0.5)", v1}, {L"Round(p.a * 1.5)", v1}, {L"Round(p.a * 2.5)", v1}, {L"Round(p.a * -0.5)", v1},
        {L"Ln(p.d)", v1}, {L"Log10(p.d)", v1}, {L"ToDegrees(p.d)", v1}, {L"ToRadians(p.d)", v1},
        {L"p.a > p.b ? 1 : 2", v1}, {L"p.a < p.b ? 1 : 2", v1}, {L"p.a >= 1 ? 1 : 2", v1}, {L"p.a <= 1 ? 1 : 2", v1}, {L"p.a == 1 ? 1 : 2", v1}, {L"p.a != 1 ? 1 : 2", v1},
        {L"p.a > 0 && p.b > 1 ? 1 : 2", v1}, {L"p.a > 0 || p.b > 1 ? 1 : 2", v1}, {L"!(p.a > 0) ? 1 : 2", v1}, {L"p.t && true ? 1 : 2", v1}, {L"p.t == true ? 1 : 2", v1},
        {L"p.v == p.v ? 1 : 2", v1}, {L"p.w != p.w ? 1 : 2", v1}, {L"p.q == p.r ? 1 : 2", v1}, {L"p.c == p.e ? 1 : 2", v1}, {L"p.m == p.m ? 1 : 2", v1}, {L"p.k != p.k ? 1 : 2", v1},
        {L"p.a > 0 ? (p.b > 1 ? 3 : 4) : 5", v1},
        // Two components
        {L"p.v + p.v", v2}, {L"p.v - Vector2(1, 2)", v2}, {L"p.v * p.v", v2}, {L"p.v / p.v", v2}, {L"p.v * p.b", v2}, {L"p.b * p.v", v2}, {L"p.v / p.b", v2}, {L"-p.v", v2},
        {L"Abs(p.v)", v2}, {L"Min(p.v, Vector2(1, 1))", v2}, {L"Max(p.v, Vector2(1, 1))", v2}, {L"Clamp(p.v, Vector2(0, 0), Vector2(1, 1))", v2}, {L"Lerp(p.v, Vector2(1, 1), p.b)", v2},
        {L"Scale(p.v, p.b)", v2}, {L"Normalize(p.v)", v2}, {L"Length(p.v)", v1}, {L"LengthSquared(p.v)", v1}, {L"Distance(p.v, Vector2(1, 1))", v1}, {L"DistanceSquared(p.v, Vector2(1, 1))", v1},
        {L"Transform(p.v, p.m)", v2}, {L"Vector2.Dot(p.v, Vector2(1, 2))", v1}, {L"Vector2.Transform(p.v, p.m)", v2}, {L"Vector2.Transform(p.v, p.k)", v2}, {L"Vector2.Transform(p.v, p.q)", v2},
        {L"Vector2.TransformNormal(p.v, p.m)", v2}, {L"Vector2.TransformNormal(p.v, p.k)", v2}, {L"Mod(p.v, Vector2(1, 1))", v2}, {L"p.v % Vector2(1, 1)", v2}, {L"Inverse(p.v)", v2}, {L"Round(p.v)", v2},
        {L"Normalize(p.v * 0)", v2}, {L"p.v.YX", v2}, {L"p.v.XX", v2},
        // Three
        {L"p.w + p.w", v3}, {L"p.w - Vector3(1, 2, 3)", v3}, {L"p.w * p.w", v3}, {L"p.w / p.w", v3}, {L"p.w * p.b", v3}, {L"p.w / p.b", v3}, {L"-p.w", v3}, {L"Abs(p.w)", v3},
        {L"Min(p.w, Vector3(1, 1, 1))", v3}, {L"Max(p.w, Vector3(1, 1, 1))", v3}, {L"Clamp(p.w, Vector3(0, 0, 0), Vector3(1, 1, 1))", v3}, {L"Lerp(p.w, Vector3(1, 1, 1), p.b)", v3},
        {L"Scale(p.w, p.b)", v3}, {L"Normalize(p.w)", v3}, {L"Length(p.w)", v1}, {L"LengthSquared(p.w)", v1}, {L"Distance(p.w, Vector3(1, 1, 1))", v1}, {L"DistanceSquared(p.w, Vector3(1, 1, 1))", v1},
        {L"Vector3.Cross(p.w, Vector3(1, 1, 3))", v3}, {L"Vector3.Dot(p.w, Vector3(1, 1, 3))", v1}, {L"Vector3.Transform(p.w, p.k)", v3}, {L"Vector3.Transform(p.w, p.q)", v3}, {L"Vector3.TransformNormal(p.w, p.k)", v3},
        {L"Transform(p.w, p.k)", v3}, {L"p.w.ZYX", v3}, {L"p.w.ZX", v2},
        // Four
        {L"p.u + p.u", v4}, {L"p.u - Vector4(1, 2, 3, 4)", v4}, {L"p.u * p.u", v4}, {L"p.u / p.u", v4}, {L"p.u * p.b", v4}, {L"p.u / p.b", v4}, {L"-p.u", v4}, {L"Abs(p.u)", v4},
        {L"Min(p.u, Vector4(1, 1, 1, 1))", v4}, {L"Max(p.u, Vector4(1, 1, 1, 1))", v4}, {L"Clamp(p.u, Vector4(0, 0, 0, 0), Vector4(1, 1, 1, 1))", v4}, {L"Lerp(p.u, Vector4(1, 1, 1, 1), p.b)", v4},
        {L"Scale(p.u, p.b)", v4}, {L"Normalize(p.u)", v4}, {L"Length(p.u)", v1}, {L"LengthSquared(p.u)", v1}, {L"Distance(p.u, Vector4(1, 1, 1, 1))", v1}, {L"DistanceSquared(p.u, Vector4(1, 1, 1, 1))", v1},
        {L"Vector4.Dot(p.u, Vector4(1, 1, 3, 1))", v1}, {L"Vector4.Transform(p.u, p.k)", v4}, {L"Vector4.Transform(p.u, p.q)", v4}, {L"Vector4.Transform(p.w, p.k)", v4}, {L"Transform(p.u, p.k)", v4}, {L"p.u.WZYX", v4},
        // Quaternions
        {L"p.q * p.r", quat}, {L"p.q + p.r", quat}, {L"p.q - p.r", quat}, {L"p.q / p.r", quat}, {L"p.q * p.b", quat}, {L"p.b * p.q", quat}, {L"Concatenate(p.q, p.r)", quat}, {L"Slerp(p.q, p.r, p.b)", quat}, {L"Slerp(p.q, Quaternion(-0.5, -0.2, 0.1, -0.7), p.b)", quat},
        {L"Slerp(p.q, p.r, 1.5)", quat}, {L"Slerp(p.q, p.q, p.b)", quat}, {L"Lerp(p.q, p.r, p.b)", quat}, {L"Quaternion.Lerp(p.q, p.r, p.b)", quat}, {L"Quaternion.Lerp(p.q, Quaternion(-0.5, -0.2, 0.1, -0.7), p.b)", quat}, {L"Normalize(p.q)", quat}, {L"Inverse(p.q)", quat},
        {L"Length(p.q)", v1}, {L"LengthSquared(p.q)", v1}, {L"Scale(p.q, p.b)", quat}, {L"Quaternion(p.a, p.b, p.n, p.d)", quat}, {L"Quaternion.CreateFromAxisAngle(p.w, p.d)", quat}, {L"Quaternion.CreateFromAxisAngle(Normalize(p.w), p.d)", quat},
        {L"Quaternion.CreateFromYawPitchRoll(p.a, p.b, p.d)", quat}, {L"Quaternion.CreateFromRotationMatrix(Matrix4x4.CreateFromYawPitchRoll(p.a, p.b, p.d))", quat}, {L"Quaternion.CreateFromRotationMatrix(p.k)", quat},
        {L"Quaternion.CreateFromRotationMatrix(Matrix4x4.CreateRotationX(3 * p.a))", quat}, {L"Quaternion.CreateFromRotationMatrix(Matrix4x4.CreateRotationY(3 * p.a))", quat}, {L"Quaternion.CreateFromRotationMatrix(Matrix4x4.CreateRotationZ(3 * p.a))", quat},
        // Matrices
        {L"p.m + p.m", m32}, {L"p.m - p.o", m32}, {L"p.m * p.o", m32}, {L"p.m * p.b", m32}, {L"p.m / p.b", m32}, {L"-p.m", m32}, {L"Scale(p.m, p.b)", m32}, {L"Inverse(p.m)", m32}, {L"Lerp(p.m, p.o, p.b)", m32}, {L"Abs(p.m)", m32},
        {L"Min(p.m, p.o)", m32}, {L"Matrix3x2(1, p.b, 3, p.d, 5, p.n)", m32}, {L"Matrix3x2.CreateFromTranslation(p.v)", m32}, {L"Matrix3x2.CreateTranslation(p.a, p.b)", m32}, {L"Matrix3x2.CreateFromScale(p.v)", m32}, {L"Matrix3x2.CreateScale(p.v)", m32},
        {L"Matrix3x2.CreateScale(p.b)", m32}, {L"Matrix3x2.CreateScale(p.a, p.b)", m32}, {L"Matrix3x2.CreateScale(p.v, Vector2(3, 4))", m32}, {L"Matrix3x2.CreateScale(p.a, p.b, Vector2(3, 4))", m32}, {L"Matrix3x2.CreateScale(p.b, Vector2(3, 4))", m32},
        {L"Matrix3x2.CreateSkew(p.a, p.b)", m32}, {L"Matrix3x2.CreateSkew(p.a, p.b, Vector2(3, 4))", m32}, {L"Matrix3x2.CreateRotation(p.d)", m32}, {L"Matrix3x2.CreateRotation(p.d, Vector2(3, 4))", m32},
        {L"p.k + p.k", m44}, {L"p.k - p.k * p.b", m44}, {L"p.k * p.k", m44}, {L"p.k / p.b", m44}, {L"-p.k", m44}, {L"Scale(p.k, p.b)", m44}, {L"Inverse(p.k)", m44}, {L"Lerp(p.k, p.k * 2, p.b)", m44},
        {L"Matrix4x4(p.m)", m44}, {L"Matrix4x4.CreateFromTranslation(p.w)", m44}, {L"Matrix4x4.CreateTranslation(p.a, p.b, p.d)", m44}, {L"Matrix4x4.CreateFromScale(p.w)", m44}, {L"Matrix4x4.CreateScale(p.b)", m44}, {L"Matrix4x4.CreateScale(p.a, p.b, p.d)", m44},
        {L"Matrix4x4.CreateScale(p.w, Vector3(3, 4, 5))", m44}, {L"Matrix4x4.CreateScale(p.b, Vector3(3, 4, 5))", m44}, {L"Matrix4x4.CreateScale(p.a, p.b, p.d, Vector3(3, 4, 5))", m44}, {L"Matrix4x4.CreateFromAxisAngle(p.w, p.d)", m44}, {L"Matrix4x4.CreateFromAxisAngle(Normalize(p.w), p.d)", m44},
        {L"Matrix4x4.CreateRotationX(p.d)", m44}, {L"Matrix4x4.CreateRotationY(p.d)", m44}, {L"Matrix4x4.CreateRotationZ(p.d)", m44}, {L"Matrix4x4.CreateRotationX(p.d, Vector3(3, 4, 5))", m44}, {L"Matrix4x4.CreateRotationY(p.d, Vector3(3, 4, 5))", m44},
        {L"Matrix4x4.CreateRotationZ(p.d, Vector3(3, 4, 5))", m44}, {L"Matrix4x4.CreatePerspective(p.a, p.b, 1, 10)", m44}, {L"Matrix4x4.CreatePerspectiveFieldOfView(p.a, p.b, 1, 10)", m44},
        {L"Matrix4x4.CreatePerspectiveOffCenter(p.b, p.d, 1, 3, 1, 10)", m44}, {L"Matrix4x4.CreateFromQuaternion(p.q)", m44}, {L"Matrix4x4.CreateFromQuaternion(Normalize(p.q))", m44}, {L"Matrix4x4.CreateFromYawPitchRoll(p.a, p.b, p.d)", m44},
    };
    auto p = g_c.CreatePropertySet();
    p.InsertScalar(L"a", 1);
    p.InsertScalar(L"b", 0.3f);
    p.InsertScalar(L"d", 2.25f);
    p.InsertScalar(L"n", -1.7f);
    p.InsertBoolean(L"t", true);
    p.InsertVector2(L"v", {1.5f, -2.5f});
    p.InsertVector3(L"w", {1.5f, -2.5f, 0.25f});
    p.InsertVector4(L"u", {1.5f, -2.5f, 0.25f, 0.75f});
    p.InsertQuaternion(L"q", {0.5f, 0.2f, -0.1f, 0.7f});
    p.InsertQuaternion(L"r", {-0.1f, 0.9f, 0.3f, 0.2f});
    p.InsertColor(L"c", {200, 220, 90, 30});
    p.InsertColor(L"e", {255, 20, 60, 180});
    p.InsertMatrix3x2(L"m", {1, 0.5f, -0.25f, 2, 7, -3});
    p.InsertMatrix3x2(L"o", {0.5f, 0, 1.25f, 1, 2, 9});
    p.InsertMatrix4x4(L"k", {1, 0.5f, 0, 0.1f, -0.25f, 2, 0.75f, 0, 0.3f, 0, 1.5f, -0.2f, 7, -3, 4, 1});
    g_keep.push_back(p);
    // A colour has no channels either: swatches.
    Cell("expression.colors", [&](auto &v) {
        int i = 0;
        for (const wchar_t *e : {
                 L"ColorRgb(255 * p.a, 200, 300 * p.b, -10)",
                 L"ColorRgb(128, 10, 20, 30)",
                 L"ColorHsl(p.d, 0.5, 0.4)",
                 L"ColorHsl(p.n, 0.5, 0.4)",
                 L"ColorHsl(8, 2, 0.6)",
                 L"ColorHsl(4, p.b, 0.7)",
                 L"ColorHsl(p.a, 0, 0.7)",
                 L"ColorLerp(p.c, p.e, p.b)",
                 L"ColorLerp(p.c, p.e, 0.8)",
                 L"ColorLerpHSL(p.c, p.e, p.b)",
                 L"ColorLerpHSL(p.e, p.c, 0.8)",
                 L"ColorLerpRGB(p.c, p.e, p.b)",
                 L"ColorLerpRGB(p.c, p.e, 2)",
                 L"Lerp(p.c, p.e, p.b)",
                 L"p.c + p.e",
                 L"p.c - p.e",
                 L"p.c * p.e",
                 L"p.c / p.e",
                 L"p.c * p.b",
                 L"Scale(p.c, p.b)",
                 L"p.c"})
        {
            auto s = Sprite(Solid(C(0, 0, 0)), 4 + i % 6 * 23.0f, 4 + i / 6 * 23.0f, 20, 20);
            v.Children().InsertAtTop(s);
            ++i;
            try
            {
                auto x = g_c.CreateExpressionAnimation(e);
                x.SetReferenceParameter(L"p", p);
                s.Brush().StartAnimation(L"Color", x);
            }
            catch (hresult_error const &)
            {
                s.Opacity(0.3f);
            }
        }
    });
    Cell("expressions", [&](auto &) {
        static const wchar_t *const c_rg32[] = {L"_11", L"_12", L"_21", L"_22", L"_31", L"_32"};
        static const wchar_t *const c_rg44[] = {L"_11", L"_12", L"_13", L"_14", L"_21", L"_22", L"_23", L"_24", L"_31", L"_32", L"_33", L"_34", L"_41", L"_42", L"_43", L"_44"};
        auto one = [&](std::string name, std::wstring const &x, std::wstring const &y) {
            auto owner = make_self<Owner>(_strdup(name.c_str()));
            owner->m_fExact = true;
            g_ends.push_back([owner] { if (owner->m_cValues) owner->Log("end"); });
            auto t = WI::InteractionTracker::CreateWithOwner(g_c, owner.as<WI::IInteractionTrackerOwner>());
            t.MaxPosition({1e6f, 1e6f, 0});
            t.MinPosition({-1e6f, -1e6f, 0});
            g_keep.push_back(t);
            try
            {
                auto e = g_c.CreateExpressionAnimation(hstring(L"Vector3(1000 + " + x + L", 1000 + " + y + L", 0)"));
                e.SetReferenceParameter(L"p", p);
                e.Target(L"Position");
                t.TryUpdatePositionWithAnimation(e);
            }
            catch (hresult_error const &r)
            {
                char sz[32];
                sprintf_s(sz, "refused 0x%08X", (unsigned)r.code());
                owner->Log(sz);
            }
        };
        const char *pszFrom = getenv("WUC_FROM"), *pszTo = getenv("WUC_TO");
        const int from = pszFrom ? atoi(pszFrom) : 0, to = pszTo ? atoi(pszTo) : 100000;
        for (Row const &r : rows)
        {
            if (&r - rows < from || &r - rows >= to)
                continue;
            // A quaternion has no channels: its matrix.
            const std::wstring n(r.e), e = (r.channels == quat ? L"Matrix4x4.CreateFromQuaternion(" : L"(") + n + L")";
            std::string name;
            for (wchar_t ch : n)
                if (ch != ' ')
                    name += (char)ch;
            if (r.channels == v1)
                one(name, e, L"0");
            else if (r.channels == m32 || r.channels == m44 || r.channels == quat)
                for (int i = 0; i < (r.channels == m32 ? 6 : 16); i += 2)
                    one(name + "#" + std::to_string(i), e + L"." + (r.channels == m32 ? c_rg32 : c_rg44)[i], e + L"." + (r.channels == m32 ? c_rg32 : c_rg44)[i + 1]);
            else
                for (size_t i = 0; i < wcslen(r.channels); i += 2)
                    one(name + "#" + std::to_string(i), e + L"." + r.channels[i], r.channels[i + 1] ? e + L"." + r.channels[i + 1] : std::wstring(L"0"));
        }
    });
}

// A visual's own properties.
static void Basics()
{
    auto one = [](const char *n, std::function<void(SpriteVisual const &)> f) {
        Cell(n, [=](auto &v) {
            auto s = Sprite(Pic(), 45, 30, 50, 40);
            f(s);
            v.Children().InsertAtTop(s);
        });
    };
    // A parent of 100 x 60 at (20, 20) with a child.
    auto two = [](const char *n, std::function<void(ContainerVisual const &, SpriteVisual const &)> f) {
        Cell(n, [=](auto &v) {
            auto p = Sprite(Solid(C(30, 60, 110)), 20, 20, 100, 60);
            auto s = Sprite(Pic(), 10, 10, 50, 40);
            p.Children().InsertAtTop(s);
            f(p, s);
            v.Children().InsertAtTop(p);
        });
    };
    const float d = 3.14159265f / 180;
    one("anchor", [](auto &s) { s.AnchorPoint({0.5f, 0.5f}); });
    one("anchor.rotation", [=](auto &s) { s.AnchorPoint({0.5f, 0.5f}); s.RotationAngle(30 * d); });
    one("anchor.center", [=](auto &s) { s.AnchorPoint({0.25f, 1}); s.CenterPoint({25, 20, 0}); s.RotationAngle(30 * d); });
    one("anchor.scale", [](auto &s) { s.AnchorPoint({1, 0}); s.Scale({1.5f, 0.5f, 1}); });
    two("anchor.relative", [](auto &, auto &s) { s.AnchorPoint({0.5f, 0.5f}); s.RelativeSizeAdjustment({0.5f, 0.5f}); s.Size({0, 0}); s.RelativeOffsetAdjustment({0.5f, 0.5f, 0}); s.Offset({0, 0, 0}); });
    two("anchor.children", [](auto &p, auto &) { p.AnchorPoint({-0.1f, 0.2f}); });
    one("center.scale", [](auto &s) { s.CenterPoint({25, 20, 0}); s.Scale({1.4f, 1.4f, 1}); });
    one("center.negative", [](auto &s) { s.CenterPoint({25, 20, 0}); s.Scale({-1, 1, 1}); });
    one("rotation.origin", [](auto &s) { s.RotationAngleInDegrees(-20); });
    one("rotation.axis.y", [](auto &s) { s.CenterPoint({25, 20, 0}); s.RotationAxis({0, 1, 0}); s.RotationAngleInDegrees(50); });
    one("rotation.axis.any", [](auto &s) { s.CenterPoint({25, 20, 0}); s.RotationAxis({1, 1, 1}); s.RotationAngleInDegrees(50); });
    one("orientation", [](auto &s) { s.CenterPoint({25, 20, 0}); s.Orientation({0, 0, 0.3826834f, 0.9238795f}); });
    one("matrix", [](auto &s) { s.TransformMatrix({1, 0.3f, 0, 0, -0.2f, 1, 0, 0, 0, 0, 1, 0, 5, -5, 0, 1}); });
    one("matrix.all", [](auto &s) {
        s.TransformMatrix({1, 0.3f, 0, 0, -0.2f, 1, 0, 0, 0, 0, 1, 0, 5, -5, 0, 1});
        s.Scale({1.2f, 0.8f, 1});
        s.RotationAngleInDegrees(20);
        s.CenterPoint({25, 20, 0});
        s.AnchorPoint({0.1f, 0.1f});
        s.Orientation({0, 0, 0.0871557f, 0.9961947f}); });
    two("matrix.perspective", [](auto &p, auto &s) {
        p.TransformMatrix({1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -0.01f, 0, 0, 0, 1});
        s.CenterPoint({25, 20, 0});
        s.RotationAxis({0, 1, 0});
        s.RotationAngleInDegrees(50); });
    two("relative.size", [](auto &, auto &s) { s.RelativeSizeAdjustment({1, 0.5f}); s.Size({-30, 5}); });
    two("relative.offset", [](auto &, auto &s) { s.RelativeOffsetAdjustment({0.5f, 0.25f, 0}); s.Offset({-20, 5, 0}); });
    two("relative.scaled", [](auto &p, auto &s) { p.Scale({0.7f, 1.2f, 1}); s.RelativeSizeAdjustment({1, 1}); s.Size({-20, -20}); });
    two("opacity.nested", [](auto &p, auto &s) { p.Opacity(0.6f); s.Opacity(0.6f); });
    two("opacity.overlap", [](auto &p, auto &) {
        p.Opacity(0.5f);
        p.Children().InsertAtTop(Sprite(Solid(C(230, 60, 40)), 40, 25, 50, 30)); });
    two("order", [](auto &p, auto &s) {
        auto a = Sprite(Solid(C(230, 60, 40)), 30, 5, 30, 30), b = Sprite(Solid(C(60, 200, 90)), 45, 20, 30, 30);
        p.Children().InsertAtBottom(a);
        p.Children().InsertAbove(b, a);
        (void)s; });
    two("hidden", [](auto &p, auto &s) {
        s.IsVisible(false);
        p.Children().InsertAtTop(Sprite(Solid(C(60, 200, 90)), 60, 20, 30, 30)); });
    one("backface.hidden", [](auto &s) { s.CenterPoint({25, 20, 0}); s.BackfaceVisibility(CompositionBackfaceVisibility::Hidden); s.RotationAxis({0, 1, 0}); s.RotationAngleInDegrees(180); });
    two("backface.child", [](auto &p, auto &s) {
        s.BackfaceVisibility(CompositionBackfaceVisibility::Hidden);
        p.CenterPoint({50, 30, 0});
        p.RotationAxis({0, 1, 0});
        p.RotationAngleInDegrees(130); });
    two("border.soft", [](auto &p, auto &s) { p.BorderMode(CompositionBorderMode::Soft); s.RotationAngleInDegrees(12); });
    two("border.hard", [](auto &p, auto &s) { p.BorderMode(CompositionBorderMode::Hard); s.RotationAngleInDegrees(12); });
    // Clips
    auto clip = [&](const char *n, std::function<CompositionClip()> f, std::function<void(ContainerVisual const &)> more = nullptr) {
        two(n, [=](auto &p, auto &s) {
            s.Offset({-10, -5, 0});
            s.Size({120, 70});
            p.Clip(f());
            if (more)
                more(p); });
    };
    clip("clip.inset", [] { return g_c.CreateInsetClip(10, 5, 20, 15); });
    clip("clip.inset.negative", [] { return g_c.CreateInsetClip(-5, -3, 20, -4); });
    clip("clip.inset.turned", [] { return g_c.CreateInsetClip(10, 5, 20, 15); }, [](auto &p) { p.RotationAngleInDegrees(10); });
    clip("clip.transform", [] {
        auto c = g_c.CreateInsetClip(10, 5, 20, 15);
        c.CenterPoint({50, 30});
        c.RotationAngleInDegrees(20);
        c.Scale({0.8f, 1});
        c.Offset({4, 3});
        return c; });
    clip("clip.anchor", [] {
        auto c = g_c.CreateInsetClip(10, 5, 20, 15);
        c.AnchorPoint({0.3f, -0.2f});
        return c; });
    clip("clip.geometry", [] {
        auto g = g_c.CreateRoundedRectangleGeometry();
        g.Size({80, 45});
        g.Offset({5, 5});
        g.CornerRadius({15, 15});
        return g_c.CreateGeometricClip(g); });
    clip("clip.geometry.ellipse", [] {
        auto g = g_c.CreateEllipseGeometry();
        g.Radius({40, 25});
        g.Center({50, 30});
        return g_c.CreateGeometricClip(g); });
    clip("clip.geometry.viewbox", [] {
        auto g = g_c.CreateEllipseGeometry();
        g.Radius({10, 10});
        g.Center({10, 10});
        auto c = g_c.CreateGeometricClip(g);
        auto b = g_c.CreateViewBox();
        b.Size({20, 20});
        c.ViewBox(b);
        return c; });
    clip("clip.nested", [] { return g_c.CreateInsetClip(10, 5, 20, 15); }, [](auto &p) {
        auto g = g_c.CreateEllipseGeometry();
        g.Radius({60, 30});
        g.Center({60, 35});
        p.Children().First().Current().Clip(g_c.CreateGeometricClip(g)); });
    one("container.size0", [](auto &s) {
        auto c = g_c.CreateContainerVisual();
        c.Offset({20, 10, 0});
        c.Children().InsertAtTop(Sprite(Solid(C(60, 200, 90)), 0, 0, 40, 40));
        s.Children().InsertAtTop(c); });
    auto round = [] {
        auto g = g_c.CreateRoundedRectangleGeometry();
        g.Size({80, 45});
        g.Offset({5, 5});
        g.CornerRadius({15, 15});
        return g_c.CreateGeometricClip(g);
    };
    clip("clip.geometry.anchor", [=] { auto c = round(); c.AnchorPoint({0.3f, -0.2f}); return c; });
    clip("clip.geometry.transform", [=] {
        auto c = round();
        c.CenterPoint({50, 30});
        c.RotationAngleInDegrees(20);
        c.Offset({4, 3});
        return c; });
    // Three levels: what a parent leaves to its children covers each child's subtree as a whole.
    two("opacity.three", [](auto &p, auto &s) {
        p.Opacity(0.5f);
        s.Children().InsertAtTop(Sprite(Solid(C(230, 60, 40)), 20, 10, 50, 30));
        p.Children().InsertAtTop(Sprite(Solid(C(60, 200, 90)), 50, 5, 30, 40)); });
    two("opacity.middle", [](auto &p, auto &s) {
        s.Opacity(0.5f);
        s.Children().InsertAtTop(Sprite(Solid(C(230, 60, 40)), 20, 10, 50, 30));
        (void)p; });
    two("opacity.clip", [=](auto &p, auto &s) {
        p.Opacity(0.5f);
        p.Clip(round());
        s.Size({80, 45}); });
    one("backface.mirrored", [](auto &s) { s.CenterPoint({25, 20, 0}); s.BackfaceVisibility(CompositionBackfaceVisibility::Hidden); s.Scale({-1, 1, 1}); });
    two("backface.twice", [](auto &p, auto &s) {
        for (Visual v : {Visual(p), Visual(s)}) {
            v.BackfaceVisibility(CompositionBackfaceVisibility::Hidden);
            v.CenterPoint({v.Size().x / 2, v.Size().y / 2, 0});
            v.RotationAxis({0, 1, 0});
            v.RotationAngleInDegrees(180); } });
    two("backface.inherited", [](auto &p, auto &s) {
        p.BackfaceVisibility(CompositionBackfaceVisibility::Hidden);
        s.CenterPoint({25, 20, 0});
        s.RotationAxis({1, 0, 0});
        s.RotationAngleInDegrees(120); });
    // With another depth: the drawing order stays.
    two("offset.z", [](auto &p, auto &s) {
        s.Offset({10, 10, 50});
        p.Children().InsertAtTop(Sprite(Solid(C(60, 200, 90)), 40, 20, 30, 30)); });
}

static void Page(int page)
{
    switch (page)
    {
    case 1: Shapes(); break;
    case 2: Brushes(); break;
    case 3: EffectBrushes(); break;
    case 4: Visuals(); break;
    case 5: Animations(); break;
    case 6: Lights(); break;
    case 7: Trackers(); break;
    case 8: Expressions(); break;
    case 9: Basics(); break;
    }
}
