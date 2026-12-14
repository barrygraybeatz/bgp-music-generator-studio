#pragma once
#include <juce_gui_basics/juce_gui_basics.h>
#include "HitmakerArtwork.h"

namespace bgp {
class StudioLook final : public juce::LookAndFeel_V4 {
public:
    StudioLook() {
        using namespace juce;
        setColour(TextButton::buttonColourId,Colour(0xff171717));
        setColour(TextButton::textColourOffId,ink);
        setColour(TextButton::textColourOnId,Colour(0xfff7f2ed));
        setColour(ComboBox::backgroundColourId,Colour(0xff080808));
        setColour(ComboBox::outlineColourId,edge);
        setColour(ComboBox::arrowColourId,ink);
        setColour(ComboBox::textColourId,Colour(0xfff7f2ed));
        setColour(PopupMenu::backgroundColourId,Colour(0xff0c0c0c));
        setColour(PopupMenu::highlightedBackgroundColourId,Colour(0xff790c09));
        setColour(TextEditor::backgroundColourId,Colour(0xff080808));
        setColour(TextEditor::outlineColourId,edge);
        setColour(TextEditor::textColourId,Colour(0xfff7f2ed));
        setColour(Label::textColourId,Colour(0xfff7f2ed));
        setColour(Slider::textBoxOutlineColourId,edge);
        setColour(Slider::textBoxBackgroundColourId,Colour(0xff080808));
        setColour(Slider::textBoxTextColourId,ink);
        setColour(Slider::thumbColourId,Colour(0xffff3e22));
        setColour(Slider::trackColourId,Colour(0xff686868));
        setColour(ToggleButton::textColourId,ink);
        setColour(ToggleButton::tickColourId,ink);
        setColour(ListBox::backgroundColourId,Colour(0xff0c0c0c));
        setColour(ScrollBar::thumbColourId,Colour(0xffb98336));
    }
    void setAccent(juce::Colour colour) {
        accent=colour;
        setColour(juce::ScrollBar::thumbColourId,accent);
        setColour(juce::Slider::thumbColourId,accent);
        setColour(juce::PopupMenu::highlightedBackgroundColourId,juce::Colour(0xff202126).interpolatedWith(accent,.25f));
        const auto recess=surface(juce::Colour(0xff080808),.11f);
        setColour(juce::ComboBox::backgroundColourId,recess);
        setColour(juce::TextEditor::backgroundColourId,recess);
        setColour(juce::Slider::textBoxBackgroundColourId,recess);
        setColour(juce::PopupMenu::backgroundColourId,recess);
        setColour(juce::ListBox::backgroundColourId,recess);
    }
    juce::Colour surface(juce::Colour base,float amount) const {
        return base.interpolatedWith(accent,amount*.28f);
    }
    static juce::Colour surfaceFor(juce::Component& component,juce::Colour base,float amount) {
        if (const auto* theme=dynamic_cast<const StudioLook*>(&component.getLookAndFeel()))
            return theme->surface(base,amount);
        return base;
    }
    juce::Colour accent{0xfff0321c};
    const juce::Colour ink{0xfff1eee9}, edge{0xff9b732c};
    void setFullWindowFinish(bool enabled) { fullWindowFinish=enabled; }

    static void railArtwork(juce::Graphics& g,juce::Rectangle<float> bounds,juce::Colour accent) {
        using namespace juce;
        static const auto rail=ImageCache::getFromMemory(HitmakerArtwork::hitmakerworkstationrail_jpg,
                                                         HitmakerArtwork::hitmakerworkstationrail_jpgSize);
        if (bounds.isEmpty() || !rail.isValid()) return;
        static std::vector<std::pair<Colour,Image>> variants;
        const auto match=std::find_if(variants.begin(),variants.end(),
            [accent](const auto& entry) { return entry.first==accent; });
        const auto index=size_t(match-variants.begin());
        if (index==variants.size()) {
            auto coloured=rail.createCopy();
            Image::BitmapData pixels(coloured,Image::BitmapData::readWrite);
            for (int y=0;y<pixels.height;++y)
                for (int x=0;x<pixels.width;++x) {
                    const auto pixel=pixels.getPixelColour(x,y);
                    if (pixel.getSaturation()<.31f || pixel.getBrightness()<.26f) continue;
                    pixels.setPixelColour(x,y,Colour::fromHSV(accent.getHue(),
                        pixel.getSaturation()*.75f+accent.getSaturation()*.25f,pixel.getBrightness(),1.f));
                }
            variants.emplace_back(accent,std::move(coloured));
        }
        const auto& art=variants[index].second;
        g.setOpacity(.84f);
        g.drawImage(art,bounds);
        g.setOpacity(1.f);
        g.setColour(accent.withAlpha(.35f));
        g.drawHorizontalLine(roundToInt(bounds.getBottom()-2),bounds.getX()+6,bounds.getRight()-6);
    }

    static void texturedMetal(juce::Graphics& g,const juce::Path& outline,juce::Rectangle<float> box) {
        using namespace juce;
        static const auto grain=ImageCache::getFromMemory(HitmakerArtwork::hitmakerworkstationgrain_jpg,
                                                          HitmakerArtwork::hitmakerworkstationgrain_jpgSize);
        if (!grain.isValid()) return;
        Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(outline);
        g.setTiledImageFill(grain,0,0,.23f);
        g.fillRect(box);
    }

    enum class PanelFinish { original, satin, brushed, carbon };

    static void workstationPanel(juce::Graphics& g,juce::Rectangle<float> box,juce::Colour accent,
                                 juce::Colour chassis={},PanelFinish material=PanelFinish::original) {
        using namespace juce;
        if (box.getWidth()<8 || box.getHeight()<8) return;
        const auto outline=bevel(box.reduced(.6f),std::min(9.f,box.getHeight()*.14f));
        g.setColour(Colour(0xb0040405));
        g.fillPath(outline,AffineTransform::translation(0,2));
        const auto tint=[chassis](Colour base,float amount) {
            return base.interpolatedWith(chassis.withBrightness(std::min(.43f,chassis.getBrightness())).withAlpha(1.f),
                                              amount*chassis.getFloatAlpha());
        };
        ColourGradient finish(tint(Colour(0xff27272a),.58f),box.getTopLeft(),
                              tint(Colour(0xff0a0a0c),.25f),box.getBottomRight(),false);
        finish.addColour(.26,tint(Colour(0xff19191c).interpolatedWith(accent,.09f),.49f));
        finish.addColour(.64,tint(Colour(0xff161619),.36f));
        g.setGradientFill(finish);
        g.fillPath(outline);
        if (material==PanelFinish::original) {
            texturedMetal(g,outline,box);
        } else if (material!=PanelFinish::satin) {
            Graphics::ScopedSaveState clip(g);
            g.reduceClipRegion(outline);
            static const auto brushing=[] {
                Image texture(Image::ARGB,32,32,true);
                for (int y=0;y<32;++y) {
                    const auto tone=(y*17+3)%11;
                    const auto shade=(tone%2 ? Colours::white : Colours::black).withAlpha(.015f+tone*.004f);
                    for (int x=0;x<32;++x) texture.setPixelAt(x,y,shade);
                }
                return texture;
            }();
            static const auto weave=[] {
                Image texture(Image::ARGB,16,16,true);
                for (int y=0;y<16;++y)
                    for (int x=0;x<16;++x) {
                        const bool warp=((x/4+y/4)&1)==0;
                        const int strand=(warp ? x : y)%4;
                        const auto shade=(strand<2 ? Colours::white : Colours::black).withAlpha(.025f+strand*.017f);
                        texture.setPixelAt(x,y,shade);
                    }
                return texture;
            }();
            g.setTiledImageFill(material==PanelFinish::brushed ? brushing : weave,0,0,1.f);
            g.fillRect(box);
        }
        g.setColour(Colour(0xc90a0806));
        g.strokePath(bevel(box.reduced(2.8f),std::min(8.f,box.getHeight()*.12f)),PathStrokeType(2.f));
        ColourGradient edgeLight(accent.interpolatedWith(Colour(0xffbfbfc2),.38f).withAlpha(.65f),box.getTopLeft(),
                                  Colour(0xff29292d),box.getBottomRight(),false);
        edgeLight.addColour(.42,Colour(0xff45454b));
        g.setGradientFill(edgeLight);
        g.strokePath(outline,PathStrokeType(1.f));
    }

    static void diagonalHousing(juce::Graphics& g,juce::Rectangle<float> box,juce::Colour accent) {
        using namespace juce;
        const auto x=box.getX(), y=box.getY(), r=box.getRight(), b=box.getBottom();
        const auto cut=std::min(box.getWidth()*.28f,box.getHeight()*.34f);
        Path shape;
        shape.startNewSubPath(x+cut+9,y);
        shape.lineTo(r-12,y); shape.lineTo(r,y+12); shape.lineTo(r,b-12);
        shape.lineTo(r-12,b); shape.lineTo(x,b); shape.lineTo(x+cut,y+9); shape.closeSubPath();
        g.setColour(Colour(0xde000000));
        g.fillPath(shape,AffineTransform::translation(0,4));
        ColourGradient graphite(Colour(0xff393837),x,y,Colour(0xff0a0a0c),r,b,false);
        graphite.addColour(.48,Colour(0xff19191c));
        graphite.addColour(.77,Colour(0xff25232b));
        g.setGradientFill(graphite); g.fillPath(shape);
        texturedMetal(g,shape,box);
        {
            Graphics::ScopedSaveState clip(g);
            g.reduceClipRegion(shape);
            ColourGradient bounce(accent.withAlpha(.33f),x+cut,y,accent.withAlpha(0.f),r,b,true);
            g.setGradientFill(bounce); g.fillRect(box);

        }
        g.setColour(Colour(0xff46444a)); g.strokePath(shape,PathStrokeType(1.5f));
        const Point<float> knee(x+cut,y+9);
        for (float width : {16.f,10.f,5.f}) {
            g.setColour(accent.withAlpha(.09f+(.16f/width)));
            g.drawLine(x+3,b-3,knee.x,knee.y,width);
        }
        g.setColour(accent.withAlpha(.89f));
        g.drawLine(x+2,b-2,knee.x,knee.y,2.3f);
        g.drawLine(x+2,b-2,r-14,b-2,1.4f);
        for (float screwY:{y+13,b-13}) {
            const Rectangle<float> screw(r-20,screwY-4,8,8);
            g.setGradientFill(ColourGradient(Colour(0xff9b8469),screw.getTopLeft(),
                                             Colour(0xff252120),screw.getBottomRight(),false));
            g.fillEllipse(screw);
            g.setColour(Colour(0xff171415));
            g.drawLine(screw.getX()+2,screw.getY()+6,screw.getRight()-2,screw.getY()+2,1);
        }
    }

    static void generateBay(juce::Graphics& g,juce::Rectangle<float> box,juce::Colour accent) {
        using namespace juce;
        const auto outline=bevel(box,std::min(21.f,box.getWidth()*.12f));
        ColourGradient deck(Colour(0xff29292e).interpolatedWith(accent,.09f),box.getTopLeft(),
                            Colour(0xff08080a),box.getBottomRight(),false);
        deck.addColour(.44,Colour(0xff1c1c20));
        g.setGradientFill(deck);
        g.fillPath(outline);
        g.setColour(accent.withAlpha(.27f));
        g.strokePath(outline,PathStrokeType(1.f));
        // A shallow diagonal inlay frames the bell without sitting behind text.
        const auto right=box.getRight()-8.f;
        const auto bottom=box.getBottom()-9.f;
        const Point<float> knee(right-20.f,bottom);
        g.setColour(accent.withAlpha(.72f));
        g.drawLine(right,bottom-21.f,knee.x,knee.y,1.5f);
        g.drawLine(knee.x,knee.y,box.getX()+box.getWidth()*.68f,bottom,1.5f);
    }

    static void metalPanel(juce::Graphics& g,juce::Rectangle<float> box,juce::Colour accent=juce::Colours::transparentBlack) {
        using namespace juce;
        static const auto grain=[] {
            Image tile(Image::ARGB,128,128,true);
            Random random(4529);
            for (int y=0;y<tile.getHeight();++y)
                for (int x=0;x<tile.getWidth();++x)
                    tile.setPixelAt(x,y,Colour::fromFloatRGBA(.75f,.69f,.59f,random.nextFloat()*.12f));
            return tile;
        }();
        if (box.getWidth()<6 || box.getHeight()<6) return;
        g.setColour(Colour(0xff080808));
        g.fillRoundedRectangle(box.translated(0,2),5);
        g.setGradientFill(ColourGradient(Colour(0xff393638).interpolatedWith(accent,.16f*accent.getFloatAlpha()),box.getTopLeft(),
                                         Colour(0xff171719),box.getBottomRight(),false));
        g.fillRoundedRectangle(box,5);
        g.setTiledImageFill(grain,0,0,.8f);
        g.fillRoundedRectangle(box.reduced(1),4);
        g.setColour(Colour(0xff766352).interpolatedWith(accent,.49f*accent.getFloatAlpha()));
        g.drawRoundedRectangle(box.reduced(.5f),5,1);
        g.setColour(Colour(0xff0a0a0b));
        g.drawRoundedRectangle(box.reduced(2),4,1.2f);
        if (box.getWidth()<120 || box.getHeight()<72) return;
        for (float x : {box.getX()+7,box.getRight()-7}) {
            for (float y : {box.getY()+7,box.getBottom()-7}) {
                const Rectangle<float> screw(x-2.5f,y-2.5f,5,5);
                g.setGradientFill(ColourGradient(Colour(0xffb58f6c),screw.getTopLeft(),Colour(0xff35271e),screw.getBottomRight(),false));
                g.fillEllipse(screw);
                g.setColour(Colour(0xff201611));
                g.drawLine(x-1.2f,y+1.2f,x+1.2f,y-1.2f,1);
            }
        }
    }

    static juce::Path bevel(juce::Rectangle<float> face,float cut) {
        juce::Path path;
        path.startNewSubPath(face.getX()+cut,face.getY());
        path.lineTo(face.getRight()-cut,face.getY());
        path.lineTo(face.getRight(),face.getY()+cut);
        path.lineTo(face.getRight(),face.getBottom()-cut);
        path.lineTo(face.getRight()-cut,face.getBottom());
        path.lineTo(face.getX()+cut,face.getBottom());
        path.lineTo(face.getX(),face.getBottom()-cut);
        path.lineTo(face.getX(),face.getY()+cut);
        path.closeSubPath();
        return path;
    }

    void drawButtonBackground(juce::Graphics& g,juce::Button& button,const juce::Colour& colour,
                              bool hover,bool down) override {
        using namespace juce;
        const auto face=button.getLocalBounds().toFloat().reduced(1.6f);
        if (face.getWidth()<6 || face.getHeight()<6) return;
        const auto cut=std::min(5.f,face.getHeight()*.16f);
        const bool active=colour==Colour(0xff790c09) || button.getToggleState();
        const bool save=button.getButtonText().startsWithIgnoreCase("Save");
        const auto path=bevel(face,cut);
        Graphics::ScopedSaveState state(g);
        g.setOpacity(button.isEnabled() ? 1.f : .44f);
        g.setColour(Colour(0xd8060504));
        g.fillPath(path,AffineTransform::translation(0,1.5f));
        const auto high=fullWindowFinish
            ? (active ? accent.darker(hover ? .15f : .40f)
                      : Colour(hover ? 0xff393531 : 0xff252321).interpolatedWith(accent,save ? .14f : .05f))
            : Colour(active ? 0xff473022 : save ? 0xff4a3726 : hover ? 0xff33302a : 0xff25231f);
        const auto low=fullWindowFinish && active ? accent.darker(1.8f) : Colour(down ? 0xff1d130e : 0xff0a0908);
        ColourGradient skin(down ? high.darker(.45f) : high,face.getCentreX(),face.getY(),
                            low,face.getCentreX(),face.getBottom(),false);
        skin.addColour(.38,high.darker(.50f));
        g.setGradientFill(skin);
        g.fillPath(path);
        ColourGradient edgeLight(fullWindowFinish ? Colour(0xff95959d).interpolatedWith(accent,active ? .55f : .13f)
                                                  : Colour(0xffcfac76),face.getTopLeft(),
                            Colour(fullWindowFinish ? 0xff28282d : 0xff3a2517),face.getBottomRight(),false);
        edgeLight.addColour(.52,Colour(fullWindowFinish ? 0xff53535b : 0xff87603a));
        edgeLight.addColour(.84,Colour(fullWindowFinish ? 0xff383840 : 0xff4f3924));
        g.setGradientFill(edgeLight);
        g.strokePath(path,PathStrokeType(button.hasKeyboardFocus(false) ? 1.8f : 1.f));
        g.setColour(Colour(fullWindowFinish ? 0x629898a0 : 0x8fd9b98d));
        g.drawHorizontalLine(roundToInt(face.getY()+2.f),face.getX()+cut+1.f,face.getRight()-cut-1.f);
        if (active) {
            const auto insert=face.reduced(cut+3.f,2.f).withHeight(1.6f).withY(face.getBottom()-3.8f);
            g.setColour(accent.brighter(.45f));
            g.fillRect(insert);
        }
    }

    static int selectorWidth(int width,int height) {
        return juce::jlimit(9,27,std::min(width/4,height-6));
    }

    void drawComboBox(juce::Graphics& g,int width,int height,bool down,
                      int,int,int,int,juce::ComboBox& box) override {
        using namespace juce;
        if (width<12 || height<10) return;
        Graphics::ScopedSaveState opacity(g);
        g.setOpacity(box.isEnabled() ? 1.f : .50f);
        const auto frame=Rectangle<float>(float(width),float(height)).reduced(1.2f);
        const auto outline=bevel(frame,3.2f);
        g.setGradientFill(ColourGradient(Colour(fullWindowFinish ? 0xff1c1c20 : 0xff211b16),frame.getTopLeft(),
                                         Colour(0xff0b0908),frame.getBottomLeft(),false));
        g.fillPath(outline);
        g.setColour(fullWindowFinish ? accent.withAlpha(box.hasKeyboardFocus(false) ? .95f : .42f)
                                     : Colour(box.hasKeyboardFocus(false) ? 0xffefc995 : 0xff695138));
        g.strokePath(outline,PathStrokeType(1.f));
        const auto bay=frame.withTrimmedLeft(frame.getWidth()-selectorWidth(width,height)).reduced(2.f);
        const auto inlay=bevel(bay,2.0f);
        ColourGradient metal(fullWindowFinish ? Colour(0xff38383f).interpolatedWith(accent,.22f)
                                              : Colour(down ? 0xffab8054 : 0xffe9c69b),
                             bay.getTopLeft(),Colour(fullWindowFinish ? 0xff16161a : 0xff513521),
                             bay.getBottomRight(),false);
        if (!fullWindowFinish) {
            metal.addColour(.46,Colour(0xff9f7855));
            metal.addColour(.63,Colour(0xffb89164));
        }
        g.setGradientFill(metal);
        g.fillPath(inlay);
        g.setColour(Colour(fullWindowFinish ? 0xff29292d : 0xff4d3523));
        g.strokePath(inlay,PathStrokeType(.8f));
        const auto c=bay.getCentre();
        const auto r=std::min(4.1f,bay.getWidth()*.29f);
        Path arrow;
        arrow.startNewSubPath(c.x-r,c.y-r*.38f);
        arrow.lineTo(c.x,c.y+r*.56f);
        arrow.lineTo(c.x+r,c.y-r*.38f);
        g.setColour(fullWindowFinish ? accent.brighter(.45f) : Colour(0xff261609));
        g.strokePath(arrow,PathStrokeType(1.45f));
    }

    juce::Font getComboBoxFont(juce::ComboBox& box) override {
        return juce::Font(juce::FontOptions(juce::jlimit(9.f,17.f,box.getHeight()*.55f))
            .withStyle("Bold").withHorizontalScale(.89f));
    }

    void positionComboBoxText(juce::ComboBox& box,juce::Label& label) override {
        const auto width=box.getWidth();
        label.setBounds(7,0,std::max(0,width-selectorWidth(width,box.getHeight())-9),box.getHeight());
        label.setFont(getComboBoxFont(box));
    }

    static void strokeGold(juce::Graphics& g,juce::Rectangle<float> box,float radius,float width) {
        using namespace juce;
        ColourGradient metal(Colour(0xfffff7d2),0,box.getY(),Colour(0xffffba32),0,box.getBottom(),false);
        metal.addColour(0.10,Colour(0xffffdc7a));
        metal.addColour(0.27,Colour(0xffad7429));
        metal.addColour(0.47,Colour(0xff543410));
        metal.addColour(0.74,Colour(0xff986016));
        metal.addColour(0.88,Colour(0xffffd974));
        metal.addColour(0.96,Colour(0xfffff0aa));
        g.setGradientFill(metal);
        g.drawRoundedRectangle(box,radius,width);
    }
    void drawButtonText(juce::Graphics& g,juce::TextButton& button,bool highlighted,bool down) override {
        const int transport=int(button.getProperties()["rackTransport"]);
        if (transport==1 || transport==2) {
            drawTransportSymbol(g,button,transport);
            return;
        }
        juce::ignoreUnused(highlighted);
        const auto box=button.getLocalBounds().reduced(5,1).translated(0,down ? 1 : 0);
        const auto legend=button.getButtonText().toUpperCase();
        g.setFont(getTextButtonFont(button,button.getHeight()));
        g.setColour(juce::Colour(0xa5080503));
        g.drawFittedText(legend,box.translated(0,1),juce::Justification::centred,1,.69f);
        g.setColour(juce::Colour(button.isEnabled() ? 0xffead6af : 0xffa18e76));
        g.drawFittedText(legend,box,juce::Justification::centred,1,.69f);
    }

    void drawToggleButton(juce::Graphics& g,juce::ToggleButton& button,bool hover,bool down) override {
        if (int(button.getProperties()["rackTransport"])!=3) {
            LookAndFeel_V4::drawToggleButton(g,button,hover,down);
            return;
        }
        drawButtonBackground(g,button,juce::Colour(0xff171717),hover,down);
        drawTransportSymbol(g,button,3);
    }

    static void drawTransportSymbol(juce::Graphics& g,juce::Button& button,int kind) {
        using namespace juce;
        const auto bounds=button.getLocalBounds().toFloat();
        const auto c=bounds.getCentre();
        const float r=std::min(bounds.getWidth(),bounds.getHeight())*.21f;
        g.setColour(Colour(0xffe6c797));
        if (kind==1) {
            Path triangle;
            triangle.addTriangle(c.x-r*.72f,c.y-r,c.x+r,c.y,c.x-r*.72f,c.y+r);
            g.fillPath(triangle);
        } else if (kind==2) {
            g.fillRect(Rectangle<float>(r*1.65f,r*1.65f).withCentre(c));
        } else {
            Path strokes;
            for (float start : {-.57f,2.57f}) {
                const float end=start+2.55f;
                strokes.addCentredArc(c.x,c.y,r,r,0,start,end,true);
                const auto tip=c.getPointOnCircumference(r,end);
                const auto v=Point<float>(std::cos(end),std::sin(end));
                const auto side=Point<float>(-v.y,v.x);
                const auto a=tip-v*r*.52f+side*r*.33f;
                const auto b=tip-v*r*.52f-side*r*.33f;
                Path arrow;
                arrow.addTriangle(tip.x,tip.y,a.x,a.y,b.x,b.y);
                g.fillPath(arrow);
            }
            g.strokePath(strokes,PathStrokeType(1.7f));
        }
    }

    juce::Font getTextButtonFont(juce::TextButton& button,int height) override {
        const auto size=juce::jlimit(8.f,23.f,height*(button.getButtonText().length()>17 ? .41f : .47f));
        return juce::Font(juce::FontOptions(size).withStyle("Bold").withHorizontalScale(.84f));
    }
    void drawRotarySlider(juce::Graphics& g,int x,int y,int width,int height,float position,
                          float start,float end,juce::Slider&) override {
        using namespace juce;
        const float size=float(std::min(width,height));
        if (size<10) return;
        const auto centre=Rectangle<float>(float(x),float(y),float(width),float(height)).getCentre();
        const auto face=Rectangle<float>(size*.69f,size*.69f).withCentre(centre);
        const auto angle=start+position*(end-start);
        g.setColour(accent.interpolatedWith(Colour(0xffefc699),.24f));
        for (int i=0;i<=16;++i) {
            const auto tick=start+(end-start)*float(i)/16.f;
            g.drawLine(Line<float>(centre.getPointOnCircumference(size*.40f,tick),
                                   centre.getPointOnCircumference(size*.46f,tick)),i%4==0 ? 1.5f : .9f);
        }
        g.setColour(Colour(0xd0000000));
        g.fillEllipse(face.expanded(2).translated(0,3));
        static const auto brass=[] {
            Image image(Image::ARGB,160,160,true);
            Random random(27);
            for (int y=0;y<160;++y) for (int x=0;x<160;++x) {
                const float dx=(x-79.5f)/79.5f, dy=(y-79.5f)/79.5f;
                const float radius=std::sqrt(dx*dx+dy*dy);
                if (radius>=1) continue;
                const auto theta=std::atan2(dy,dx);
                const float sheen=.24f*std::cos(2*theta+.72f)*std::min(1.f,radius*12.f);
                const float brush=.035f*std::sin(radius*690.f)+.025f*(random.nextFloat()-.5f);
                const float light=std::clamp(.64f+sheen+brush+(radius>.89f ? .13f*std::cos(theta+.8f) : 0.f),0.f,1.f);
                image.setPixelAt(x,y,Colour::fromFloatRGBA(light,light*.78f,light*.56f,1));
            }
            return image;
        }();
        g.setOpacity(1.f);
        if (fullWindowFinish) {
            ColourGradient cap(Colour(0xff424345),face.getTopLeft(),Colour(0xff060606),face.getBottomRight(),false);
            cap.addColour(.49,Colour(0xff19191a));
            g.setGradientFill(cap);
            g.fillEllipse(face);
            g.setColour(Colour(0xff6d6661));
            g.drawEllipse(face.reduced(1.f),std::max(1.f,size*.022f));
            const auto radius=size*.37f;
            Path ring;
            ring.addCentredArc(centre.x,centre.y,radius,radius,0,start,end,true);
            g.setColour(Colour(0xff202024));
            g.strokePath(ring,PathStrokeType(std::max(1.7f,size*.038f)));
            if (position>0) {
                Path level;
                level.addCentredArc(centre.x,centre.y,radius,radius,0,start,angle,true);
                g.setColour(accent.brighter(.18f));
                g.strokePath(level,PathStrokeType(std::max(1.4f,size*.031f)));
            }
        } else g.drawImage(brass,face);
        g.setColour(fullWindowFinish ? accent.brighter(.63f) : Colour(0xfff9ddb9));
        g.drawLine(Line<float>(centre.getPointOnCircumference(size*.20f,angle),
                               centre.getPointOnCircumference(size*.32f,angle)),std::max(1.2f,size*.024f));

    }
private:
    bool fullWindowFinish=false;
};
}
