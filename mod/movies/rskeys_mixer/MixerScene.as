// RS-Keylights' mixer, laid out as the Launchkey's mixer: two pages of eight columns, as its knobs are, each column
// with its name, a fader and its percent, and two pads below it, square as the Launchkey's: on top its mute (its colour
// playing, red muted), below its lit keys (on or off; the drum part's: the beat lights). The faders are the game's own
// sliders (its track, fill and handle, the shared library's images), turned upright, the fill in the column's colour.
//
// Its pages, as the Launchkey's mixer's (its buttons right of its knobs, ▲ and ▼, the page's lit):
// - the MIDI mixer (the keyboard's: the tone mixer, as it was): the song's parts 1 to 6, the Launchkey keys (7), all of them (8, kind "all": the loudest; moved,
//   it moves them all as much; its pad the sound on or off). A drum part not made yet (its kind "drums:make"; being made, "drums:42%"): its fader greyed, and its top
//   pad makes it, as the Launchkey's.
// - the stem mixer: the game's song's bass and guitar (2, 3: rearmed-mods' Song Stems; kind "stem:bass",
//   "stem:guitar"; ":wait" after, dim: not the part played, its level waiting its turn; ":off", greyed: Song Stems
//   off; muted, its level kept, greyed, its pad dimmed, not red), the game's Music (7, apart), and MASTER (8, kind "all": the bass and guitar together, as the tone
//   mixer's all; its pad the sound on or off, as on every page).
// Each column in a dark slot, as the Launchkey's pads sit (the focused one's edge lit). A page's all muted (its pad:
// the tone mixer's the sound off; the stem mixer's, its parts), the page's columns greyed with it, the Music aside.
// - TONES (its own screen, Page "tones"): each part's tone on the knobs' page (tone, palm mutes, harmonics), a column
//   each as the Launchkey's knobs (the drum kit; the keys' tone, 7th): its ▲ ▼ (Up/Down) a step on or back
//   ("ID=tone:1"), and its pad below whether it follows the song's tone changes (Space: "ID=follow"; none, dark). Its
//   page as the Launchkey's up arrow has it: three squares (the one it's on filled) left of its ▲ (Page Up: "field=1").
// ▲ and ▼ at the panel's top right, right of the columns (the columns below the game's arrangement icon, which it draws
// over the menus), or Page Up/Down,
// turn them ("page=parts", "page=stems" for riffloop: the Launchkey's mixer follows), and the Launchkey's turn them
// too (RskPage). It opens on its screen's page (MIXER's, STEM MIXER's: its data's Page, and riffloop's RskPage).
//
// Its rows come from riffloop (the screen's data: Buttons, a row each, its column its SortOrder: 0-7 the tone mixer's,
// 8-15 the stem mixer's); what's done here goes back one change at a time through RskTake (the frame's), which
// riffloop asks each frame: "ID=PERCENT", "ID=mute", "ID=lights", "page=stems".
//
// Keys: Left/Right a column, Up/Down its fader 5%, Return its top pad, Space its bottom pad (riffloop gives them, RskKey:
// the game's menus keep its keys from their movies). The mouse: a fader dragged, a pad clicked (the game keeps the
// pointer from its movies too: riffloop says where it is, RskPointer, in the movie's 1280 x 720, and when its button
// goes down and up, RskMouse).
class rs.views.optionsmenu.controls.MixerScene extends rs.controls.BaseControl implements rs.controls.IControl
{
   var attachMovie;
   var createEmptyMovieClip;
   var getNextHighestDepth;
   var mDataObj;
   var mImages;
   var onEnterFrame;
   static var CLASS_NAME = "MixerScene";
   static var COLUMNS = 8;
   static var LEFT = 68;
   static var STEP = 138;
   static var TOP = 158;
   static var HEIGHT = 222;
   static var LABEL_Y = 110;
   static var PANEL_Y = 30;
   static var PANEL_H = 600;
   static var PAD = 60;
   static var PAD_TOP = 428;
   static var PAD_GAP = 68;
   static var RADIUS = 8;
   static var TRACK_W = 24;
   static var CAP_SCALE = 100;
   static var HELP_Y = 572;
   static var PAGE_X = 1182;
   static var PAGE_Y = 106;
   static var PAGE_SIZE = 36;
   static var PAGE_GAP = 42;
   static var STEP_KEY = 5;
   static var HOLD_MS = 600;
   static var MUTED_CLR = 16719904;
   static var ON_CLR = 65320;
   static var OFF_CLR = 3158064;
   static var TRACK_CLR = 5263440;
   static var FOCUS_CLR = 2483199;
   static var SLOT_H = 462;
   static var STEP_UP_Y = 152;
   static var TONE_Y = 192;
   static var STEP_DOWN_Y = 346;
   var mCols;
   var mFocus;
   var mFocusOf;
   var mDrag;
   var mChanges;
   var mActive;
   var mPointerX;
   var mPointerY;
   var mPage;
   var mTitles;
   var mHelps;
   var mField;
   var mHeldField;
   function MixerScene()
   {
      super();
      this.mCols = new Array();
      this.mChanges = new Array();
      this.mFocus = 0;
      this.mFocusOf = {parts:0,stems:COLUMNS};
      this.mDrag = -1;
      this.mActive = false;
      this.mPointerX = -1;
      this.mPointerY = -1;
      this.mPage = "parts";
      this.mField = 0;
      this.mHeldField = 0;
   }
   function Pointer(x, y)
   {
      this.mPointerX = x;
      this.mPointerY = y;
      if(this.mDrag >= 0 && this.mActive)
      {
         this.SetValue(this.mDrag,100 * (TOP + HEIGHT - y) / HEIGHT);
      }
   }
   function GetClassName()
   {
      return CLASS_NAME;
   }
   function Init(dataObj)
   {
      super.Init(dataObj);
      this.mPage = this.mDataObj.Page == "stems" || this.mDataObj.Page == "tones" ? this.mDataObj.Page : "parts";
      this.ReadRows(true);
      this.mFocus = this.FirstColumn(this.Base());
      this.DrawAll();
      var self = this;
      this.onEnterFrame = function()
      {
         self.OnFrame();
      };
      this.mActive = true;
   }
   function Update(dataObj)
   {
      super.Update(dataObj);
      this.ReadRows(false);
      if(this.mCols[this.mFocus] == undefined)
      {
         this.mFocus = this.FirstColumn(this.Base());
      }
      this.DrawAll();
   }
   function TransitionIn(thisObj, onComplete)
   {
      thisObj._alpha = 0;
      thisObj.mActive = true;
      if(super.TransitionIn(thisObj,onComplete))
      {
         com.greensock.TweenLite.to(thisObj,0.4,{_alpha:100,ease:com.greensock.easing.Quart.easeOut,onComplete:onComplete});
         return true;
      }
      return false;
   }
   function TransitionOut(thisObj, onComplete)
   {
      thisObj.mActive = false;
      thisObj.mDrag = -1;
      com.greensock.TweenLite.to(thisObj,0.3,{_alpha:0,ease:com.greensock.easing.Quart.easeOut,onComplete:onComplete});
      return true;
   }
   function OnPendingAssetsLoaded(evtObj)
   {
      super.OnPendingAssetsLoaded(evtObj);
   }
   function GetUILayoutData()
   {
      return new Array();
   }
   function InitImages()
   {
      this.mImages.background = this.attachMovie("tools_frame_9slice","backgroundMC",this.getNextHighestDepth(),{_x:40,_y:PANEL_Y,_width:1200,_height:PANEL_H,_alpha:85});
   }
   // Each page's title and key help (shown as it's on)
   function InitTextFields()
   {
      var title = {font:rs.common.Prefs.$HEADLINE_FONT,size:30,color:rs.common.Prefs.WHITE_CLR};
      var help = {font:rs.common.Prefs.$BODY_FONT,size:16,color:rs.common.Prefs.GREY_CLR_HILITE};
      this.mTitles = {parts:this.CreateTextField("titleTF",this.getNextHighestDepth(),{_x:LEFT,_y:40,text:"RS-KEYLIGHTS MIDI MIXER",textFilter:"bigDropShadow",format:title}),stems:this.CreateTextField("stemsTitleTF",this.getNextHighestDepth(),{_x:LEFT,_y:40,text:"RS-KEYLIGHTS STEM MIXER",textFilter:"bigDropShadow",format:title})};
      this.mTitles.tones0 = this.CreateTextField("tones0TF",this.getNextHighestDepth(),{_x:LEFT,_y:40,text:"RS-KEYLIGHTS TONES",textFilter:"bigDropShadow",format:title});
      this.mTitles.tones1 = this.CreateTextField("tones1TF",this.getNextHighestDepth(),{_x:LEFT,_y:40,text:"RS-KEYLIGHTS TONES: PALM MUTES",textFilter:"bigDropShadow",format:title});
      this.mTitles.tones2 = this.CreateTextField("tones2TF",this.getNextHighestDepth(),{_x:LEFT,_y:40,text:"RS-KEYLIGHTS TONES: HARMONICS",textFilter:"bigDropShadow",format:title});
      this.mHelps = {tones:this.CreateTextField("tonesHelpTF",this.getNextHighestDepth(),{_x:LEFT,_y:HELP_Y,textFilter:"smallDropShadow",text:"LEFT/RIGHT: COLUMN    UP/DOWN: TONE    SPACE: FOLLOW THE SONG'S TONE CHANGES    PAGE UP: TONE, PALM MUTES, HARMONICS    MOUSE: CLICK",format:help}),parts:this.CreateTextField("helpTF",this.getNextHighestDepth(),{_x:LEFT,_y:HELP_Y,textFilter:"smallDropShadow",text:"LEFT/RIGHT: COLUMN    UP/DOWN: LEVEL    RETURN: TOP PAD    SPACE: BOTTOM PAD    PAGE UP/DOWN: PAGE    MOUSE: DRAG, CLICK",format:help}),stems:this.CreateTextField("stemsHelpTF",this.getNextHighestDepth(),{_x:LEFT,_y:HELP_Y,textFilter:"smallDropShadow",text:"LEFT/RIGHT: COLUMN    UP/DOWN: LEVEL    RETURN: MUTE    PAGE UP/DOWN: PAGE    MOUSE: DRAG, CLICK",format:help})};
   }
   // The page's first column (Base(): its first's number)
   function Base()
   {
      return this.mPage == "stems" ? COLUMNS : 0;
   }
   function Tones()
   {
      return this.mPage == "tones";
   }
   function FirstColumn(base)
   {
      for(var i = base; i < base + COLUMNS; i++)
      {
         if(this.mCols[i] != undefined)
         {
            return i;
         }
      }
      return base;
   }
   // The rows into columns, by their SortOrder (first: everything; later: what riffloop says now, but not a column's
   // value, mute or lit keys changed here a moment ago, which riffloop's rows are still behind)
   function ReadRows(first)
   {
      var rows = this.mDataObj.Buttons;
      var now = getTimer();
      for(var id in rows)
      {
         var r = rows[id];
         var i = Number(r.SortOrder);
         if(isNaN(i) || i < 0 || i >= 2 * COLUMNS)
         {
            continue;
         }
         var c = this.mCols[i];
         if(c == undefined || c.id != r.ID)
         {
            c = {id:r.ID,held:0,heldMute:0,heldLights:0,heldMake:0,heldFollow:0};
            this.mCols[i] = c;
            first = true;
         }
         c.label = r.Label;
         var kind = r.Kind == undefined ? "" : String(r.Kind);
         c.making = kind.indexOf("drums:") == 0 ? kind.substr(6) : "";
         c.state = "";
         c.stem = kind.indexOf("stem:") == 0;
         if(c.stem)  // (the game's song's: "stem:PART", ":wait" or ":off" after)
         {
            var words = kind.split(":");
            kind = words[1];
            c.state = words.length > 2 ? words[2] : "";
         }
         c.kind = c.making == "" ? kind : "drums";
         if(c.making == "make" && c.heldMake > 0 && now - c.heldMake < 3000)  // (pressed: being made)
         {
            c.making = "0%";
         }
         if(first || now - c.heldLights > HOLD_MS)
         {
            c.lights = r.Lights == undefined ? -1 : Number(r.Lights);
         }
         if(r.Tone != undefined)  // (TONES': "NUMBER|GROUP|NAME", whether it follows the song's tone changes, the page)
         {
            var said = String(r.Tone).split("|");
            c.number = said[0];
            c.group = said.length > 1 ? said[1] : "";
            c.name = said.length > 2 ? said[2] : "";
            if(first || now - c.heldFollow > HOLD_MS)
            {
               c.follow = r.Follow == undefined ? -1 : Number(r.Follow);
            }
            if(first || now - this.mHeldField > HOLD_MS)
            {
               this.mField = Number(r.Field) || 0;
            }
         }
         if(first || now - c.held > HOLD_MS)
         {
            c.value = Number(r.Value);
         }
         if(first || now - c.heldMute > HOLD_MS)
         {
            c.muted = r.Muted == true || r.Muted == "true" || r.Muted == 1;
         }
      }
      this.AllValue();
   }
   // A column silenced by its page's all (muted), the Music aside (its own mute kept, shown when it's back)
   function Silenced(i)
   {
      var c = this.mCols[i];
      if(c == undefined || c.kind == "all" || c.kind == "music")
      {
         return false;
      }
      var base = i < COLUMNS ? 0 : COLUMNS;
      for(var k = base; k < base + COLUMNS; k++)
      {
         var a = this.mCols[k];
         if(a != undefined && a.kind == "all")
         {
            return a.muted == true;
         }
      }
      return false;
   }
   // A column that can't be moved or muted (yet): a drum part not made, the game's song's parts without Song Stems
   function Locked(c)
   {
      return c.making != "" || c.state == "off";
   }
   // Each page's all (MASTER): the loudest of its page's parts, the Music aside (moving it moves them all as much)
   function AllValue()
   {
      for(var base = 0; base < 2 * COLUMNS; base += COLUMNS)
      {
         var most = 0;
         var c;
         for(var i = base; i < base + COLUMNS; i++)
         {
            c = this.mCols[i];
            if(c != undefined && c.kind != "all" && c.kind != "music" && !this.Locked(c) && c.value > most)
            {
               most = c.value;
            }
         }
         for(i = base; i < base + COLUMNS; i++)
         {
            c = this.mCols[i];
            if(c != undefined && c.kind == "all")
            {
               c.value = most;
            }
         }
      }
   }
   function KindColour(kind)
   {
      if(kind == "lead" || kind == "guitar")
      {
         return 16734720;
      }
      if(kind == "rhythm")
      {
         return 65320;
      }
      if(kind == "bass")
      {
         return 23295;
      }
      if(kind == "drums")
      {
         return 13158600;
      }
      if(kind == "keys")
      {
         return 7864575;
      }
      if(kind == "music")
      {
         return 51400;
      }
      return 16777215;
   }
   // A colour dimmed (most of the way to the dark pads'): a part waiting its turn
   function Dim(colour)
   {
      var r = (colour >> 16 & 255) * 0.4 + (OFF_CLR >> 16 & 255) * 0.6;
      var g = (colour >> 8 & 255) * 0.4 + (OFF_CLR >> 8 & 255) * 0.6;
      var b = (colour & 255) * 0.4 + (OFF_CLR & 255) * 0.6;
      return Math.round(r) << 16 | Math.round(g) << 8 | Math.round(b);
   }
   function Rect(mc, x, y, w, h, colour, alpha)
   {
      mc.beginFill(colour,alpha);
      mc.moveTo(x,y);
      mc.lineTo(x + w,y);
      mc.lineTo(x + w,y + h);
      mc.lineTo(x,y + h);
      mc.lineTo(x,y);
      mc.endFill();
   }
   function Text(mc, name, x, y, w, text, size, colour, font, plain)
   {
      var tf = mc[name];
      if(tf == undefined)
      {
         tf = mc.createTextField(name,mc.getNextHighestDepth(),x,y,w,size + 10);
         tf.embedFonts = true;
         tf.selectable = false;
         if(plain != true)
         {
            tf.filters = [rs.common.TextDefinitions.smallDropShadow];
         }
      }
      var f = new TextFormat();
      f.font = font == undefined ? rs.common.Prefs.$BODY_FONT : font;
      f.size = size;
      f.color = colour;
      f.align = "center";
      tf.text = text;
      tf.setTextFormat(f);
      return tf;
   }
   function DrawAll()
   {
      var tones = this.Tones();
      this.mTitles.tones0._visible = tones && this.mField == 0;
      this.mTitles.tones1._visible = tones && this.mField == 1;
      this.mTitles.tones2._visible = tones && this.mField == 2;
      this.mHelps.tones._visible = tones;
      if(tones)
      {
         this.mTitles.parts._visible = this.mTitles.stems._visible = false;
         this.mHelps.parts._visible = this.mHelps.stems._visible = false;
         for(var t = 0; t < 2 * COLUMNS; t++)
         {
            this["fader" + t]._visible = false;
            if(t < COLUMNS)
            {
               this.DrawToneColumn(t);
            }
            else
            {
               this["col" + t]._visible = false;
            }
         }
         this.DrawPages();
         return undefined;
      }
      var base = this.Base();
      for(var i = 0; i < 2 * COLUMNS; i++)
      {
         if(i >= base && i < base + COLUMNS)
         {
            this.DrawColumn(i);
         }
         else
         {
            this["col" + i]._visible = false;
            this["fader" + i]._visible = false;
         }
      }
      var parts = this.mPage == "parts";
      this.mTitles.parts._visible = parts;
      this.mTitles.stems._visible = !parts;
      this.mHelps.parts._visible = parts;
      this.mHelps.stems._visible = !parts;
      this.DrawNote();
      this.DrawPages();
   }
   // The stem mixer's word on its game's song's parts, in its empty middle: Song Stems off, or none of them
   function DrawNote()
   {
      var note = this["noteMC"];
      if(note == undefined)
      {
         note = this.createEmptyMovieClip("noteMC",this.getNextHighestDepth());
      }
      var off = false;
      var any = false;
      for(var i = COLUMNS; i < 2 * COLUMNS; i++)
      {
         var c = this.mCols[i];
         if(c != undefined && c.kind != "music" && c.kind != "all")
         {
            any = true;
            off = off || c.state == "off";
         }
      }
      var text = off ? "SONG STEMS IS OFF: TURN IT ON IN THE MODS" : (any ? "" : "THE GAME'S SONG'S PARTS NEED REARMED-MODS");
      this.Text(note,"noteTF",LEFT + 3 * STEP,TOP + HEIGHT / 2 - 14,4 * STEP,text,20,rs.common.Prefs.GREY_CLR_HILITE);
      note._visible = this.mPage == "stems";
   }
   // The page buttons, as the Launchkey's (right of its knobs): ▲ the tone mixer, ▼ the stem mixer, the page's lit
   function DrawPages()
   {
      var mc = this["pagesMC"];
      if(mc == undefined)
      {
         mc = this.createEmptyMovieClip("pagesMC",this.getNextHighestDepth());
      }
      mc.clear();
      if(this.Tones())  // (its ▲, lit as the Launchkey's on the arrangements; the page it's on, a square each)
      {
         this.PageButton(mc,PAGE_Y,true,true);
         for(var k = 0; k < 3; k++)
         {
            var bx = PAGE_X - 12 - (3 - k) * 14 - (2 - k) * 6;
            mc.lineStyle(2,16777215,100);
            this.Rect(mc,bx,PAGE_Y + 11,14,14,16777215,k == this.mField ? 100 : 0);
            mc.lineStyle(undefined);
         }
         return undefined;
      }
      this.PageButton(mc,PAGE_Y,true,this.mPage == "parts");
      this.PageButton(mc,PAGE_Y + PAGE_GAP,false,this.mPage == "stems");
   }
   function PageButton(mc, y, up, lit, x, w, h)
   {
      x = x == undefined ? PAGE_X : x;
      w = w == undefined ? PAGE_SIZE : w;
      h = h == undefined ? PAGE_SIZE : h;
      mc.lineStyle(2,16777215,lit ? 35 : 15);
      this.Round(mc,x,y,w,h,6,lit ? 14540253 : OFF_CLR,lit ? 100 : 90);
      mc.lineStyle(undefined);
      var cx = x + w / 2;
      var cy = y + h / 2;
      var tip = up ? -7 : 7;
      mc.beginFill(lit ? 1710618 : rs.common.Prefs.GREY_CLR_HILITE,100);
      mc.moveTo(cx - 9,cy - tip * 0.7);
      mc.lineTo(cx + 9,cy - tip * 0.7);
      mc.lineTo(cx,cy + tip);
      mc.lineTo(cx - 9,cy - tip * 0.7);
      mc.endFill();
   }
   // TONES: a column's tone (its ▲ ▼), the field the knobs are on: in rows of text, as many as its name takes
   function Lines(mc, name, x, y, w, h, text, size, colour)
   {
      var tf = mc[name];
      if(tf == undefined)
      {
         tf = mc.createTextField(name,mc.getNextHighestDepth(),x,y,w,h);
         tf.embedFonts = true;
         tf.selectable = false;
         tf.multiline = true;
         tf.wordWrap = true;
         tf.filters = [rs.common.TextDefinitions.smallDropShadow];
      }
      var f = new TextFormat();
      f.font = rs.common.Prefs.$BODY_FONT;
      f.size = size;
      f.color = colour;
      f.align = "center";
      tf.text = text;
      tf.setTextFormat(f);
      return tf;
   }
   function DrawToneColumn(i)
   {
      var c = this.mCols[i];
      var mc = this["col" + i];
      if(mc == undefined)
      {
         mc = this.createEmptyMovieClip("col" + i,this.getNextHighestDepth());
      }
      mc.clear();
      mc._visible = i < COLUMNS - 1;  // (its 8th: its page's squares and ▲ above)
      var x = LEFT + i * STEP;
      var cx = x + STEP / 2;
      mc.lineStyle(2,0,60);
      this.Round(mc,x + 8,LABEL_Y - 6,STEP - 16,SLOT_H,12,0,14);
      mc.lineStyle(undefined);
      if(c == undefined)
      {
         this.Text(mc,"labelTF",x,LABEL_Y,STEP,"",22,rs.common.Prefs.GREY_CLR,rs.common.Prefs.$HEADLINE_FONT);
         this.Text(mc,"numberTF",x,TONE_Y,STEP,"",34,rs.common.Prefs.WHITE_CLR,rs.common.Prefs.$HEADLINE_FONT);
         this.Text(mc,"groupTF",x,TONE_Y + 46,STEP,"",14,rs.common.Prefs.GREY_CLR_HILITE);
         this.Lines(mc,"nameTF",x + 8,TONE_Y + 68,STEP - 16,76,"",16,rs.common.Prefs.WHITE_CLR);
         this.Text(mc,"bottomTF",x,PAD_TOP + PAD_GAP,STEP,"",14,rs.common.Prefs.GREY_CLR,undefined,true);
         return undefined;
      }
      var colour = this.KindColour(c.kind);
      if(i == this.mFocus)
      {
         mc.lineStyle(3,FOCUS_CLR,100);
         this.Round(mc,x + 8,LABEL_Y - 6,STEP - 16,SLOT_H,12,0,0);
         mc.lineStyle(undefined);
      }
      this.Text(mc,"labelTF",x,LABEL_Y,STEP,c.label,22,colour,rs.common.Prefs.$HEADLINE_FONT);
      this.PageButton(mc,STEP_UP_Y,true,true,cx - 22,44,30);
      this.Text(mc,"numberTF",x,TONE_Y,STEP,c.number,34,rs.common.Prefs.WHITE_CLR,rs.common.Prefs.$HEADLINE_FONT);
      this.Text(mc,"groupTF",x,TONE_Y + 46,STEP,c.group.toUpperCase(),14,rs.common.Prefs.GREY_CLR_HILITE);
      this.Lines(mc,"nameTF",x + 8,TONE_Y + 68,STEP - 16,76,c.name,16,rs.common.Prefs.WHITE_CLR);
      this.PageButton(mc,STEP_DOWN_Y,false,true,cx - 22,44,30);
      if(c.kind == "keys" || c.kind == "drums")  // (theirs: no tone changes to follow)
      {
         this.Text(mc,"bottomTF",x,PAD_TOP + PAD_GAP,STEP,"",14,rs.common.Prefs.GREY_CLR,undefined,true);
      }
      else
      {
         this.Pad(mc,"bottomTF",cx - PAD / 2,PAD_TOP + PAD_GAP,c.follow > 0,c.follow == 0 ? this.Dim(colour) : colour,c.follow > 0 ? "FOLLOW" : c.follow == 0 ? "FIXED" : "-");
      }
   }
   // TONES: a step on or back for a column's tone; whether its tone follows the song's tone changes; the next page
   function StepTone(i, step)
   {
      var c = this.mCols[i];
      if(c != undefined)
      {
         this.Say(c.id + "=tone:" + step);
      }
   }
   function ToggleFollow(i)
   {
      var c = this.mCols[i];
      if(c == undefined || c.follow < 0 || c.kind == "keys" || c.kind == "drums")
      {
         return undefined;
      }
      c.follow = c.follow > 0 ? 0 : 1;  // (shown at once: riffloop's rows say it next)
      c.heldFollow = getTimer();
      this.Say(c.id + "=follow");
      this.DrawToneColumn(i);
   }
   function NextField(step)
   {
      this.mField = (this.mField + step + 3) % 3;
      this.mHeldField = getTimer();
      this.Say("field=" + this.mField);
      this.DrawAll();
   }
   // To a page (by its buttons, Page Up/Down: for riffloop too; by the Launchkey's, RskPage: not), on the column it
   // was on last (TONES: its own, always)
   function SetPage(page, say)
   {
      if(page == "tones" && !this.Tones())  // (TONES opened, its data not saying: riffloop's RskPage)
      {
         this.mPage = "tones";
         this.mFocus = this.FirstColumn(0);
         this.DrawAll();
         return undefined;
      }
      if(page != "parts" && page != "stems" || page == this.mPage || this.Tones())
      {
         return undefined;
      }
      this.mFocusOf[this.mPage] = this.mFocus;
      this.mPage = page;
      this.mDrag = -1;
      this.mFocus = this.mCols[this.mFocusOf[page]] != undefined ? this.mFocusOf[page] : this.FirstColumn(this.Base());
      if(say)
      {
         this.Say("page=" + page);
      }
      this.DrawAll();
   }
   function Round(mc, x, y, w, h, r, colour, alpha)
   {
      mc.beginFill(colour,alpha);
      mc.moveTo(x + r,y);
      mc.lineTo(x + w - r,y);
      mc.curveTo(x + w,y,x + w,y + r);
      mc.lineTo(x + w,y + h - r);
      mc.curveTo(x + w,y + h,x + w - r,y + h);
      mc.lineTo(x + r,y + h);
      mc.curveTo(x,y + h,x,y + h - r);
      mc.lineTo(x,y + r);
      mc.curveTo(x,y,x + r,y);
      mc.endFill();
   }
   // Dark text on a light pad, white on a dark one
   function Ink(colour)
   {
      var r = colour >> 16 & 255;
      var g = colour >> 8 & 255;
      var b = colour & 255;
      return (r * 299 + g * 587 + b * 114) / 1000 > 150 ? 1710618 : 16777215;
   }
   // A pad, square as the Launchkey's: lit in its colour, or dark; its word on it
   function Pad(mc, name, x, y, lit, colour, word)
   {
      var fill = lit ? colour : OFF_CLR;
      mc.lineStyle(2,16777215,lit ? 35 : 15);
      this.Round(mc,x,y,PAD,PAD,RADIUS,fill,lit ? 100 : 90);
      mc.lineStyle(undefined);
      this.Text(mc,name,x - 10,y + PAD / 2 - 11,PAD + 20,word,14,lit ? this.Ink(fill) : rs.common.Prefs.GREY_CLR_HILITE,undefined,true);
   }
   // The game's slider, upright (its images in a clip turned a quarter: along it, upwards): made once a column
   function Fader(i)
   {
      var f = this["fader" + i];
      if(f != undefined)
      {
         return f;
      }
      f = this.createEmptyMovieClip("fader" + i,this.getNextHighestDepth());
      f._rotation = -90;
      f._x = LEFT + i % COLUMNS * STEP + STEP / 2 - TRACK_W / 2;
      f._y = TOP + HEIGHT;
      var track = f.createEmptyMovieClip("track",1);
      track.attachBitmap(flash.display.BitmapData.loadBitmap("SliderTrack.png"),1);
      track._width = HEIGHT;
      var fill = f.attachMovie("slidertrack_on_mc","fill",2);
      if(fill != undefined)
      {
         fill.originalWidth = fill._width;
      }
      var cap = f.createEmptyMovieClip("cap",3);
      cap.attachBitmap(flash.display.BitmapData.loadBitmap("SliderHandle.png"),1);
      cap._yscale = CAP_SCALE;
      cap._y = TRACK_W / 2 - TRACK_W * CAP_SCALE / 200;
      f.ok = track._width > 0 && cap._width > 0;
      return f;
   }
   function DrawColumn(i)
   {
      var c = this.mCols[i];
      var mc = this["col" + i];
      if(mc == undefined)
      {
         mc = this.createEmptyMovieClip("col" + i,this.getNextHighestDepth());
      }
      mc.clear();
      mc._visible = true;
      var x = LEFT + i % COLUMNS * STEP;
      var cx = x + STEP / 2;
      var f = this["fader" + i];
      mc.lineStyle(2,0,60);  // (its slot)
      this.Round(mc,x + 8,LABEL_Y - 6,STEP - 16,SLOT_H,12,0,14);
      mc.lineStyle(undefined);
      if(c == undefined)
      {
         this.Text(mc,"labelTF",x,LABEL_Y,STEP,"",22,rs.common.Prefs.GREY_CLR,rs.common.Prefs.$HEADLINE_FONT);
         this.Text(mc,"valueTF",x,TOP + HEIGHT + 14,STEP,"",20,rs.common.Prefs.GREY_CLR);
         this.Text(mc,"topTF",x,PAD_TOP,STEP,"",14,rs.common.Prefs.GREY_CLR,undefined,true);
         this.Text(mc,"bottomTF",x,PAD_TOP + PAD_GAP,STEP,"",14,rs.common.Prefs.GREY_CLR,undefined,true);
         if(f != undefined)
         {
            f._visible = false;
         }
         return undefined;
      }
      var waiting = c.state == "wait";
      var silenced = this.Silenced(i);
      var colour = waiting || silenced ? this.Dim(this.KindColour(c.kind)) : this.KindColour(c.kind);
      if(i == this.mFocus)
      {
         mc.lineStyle(3,FOCUS_CLR,100);
         this.Round(mc,x + 8,LABEL_Y - 6,STEP - 16,SLOT_H,12,0,0);
         mc.lineStyle(undefined);
      }
      var px = cx - PAD / 2;
      var locked = this.Locked(c);
      var level = locked ? 0 : Math.max(0,Math.min(100,c.value));
      f = this.Fader(i);
      f._visible = true;
      f._alpha = locked ? 40 : 100;
      f.cap._visible = !locked;
      if(f.ok)
      {
         var along = HEIGHT * level / 100;
         if(f.fill != undefined)
         {
            f.fill._xscale = along / f.fill.originalWidth * 100;
            var tint = new flash.geom.ColorTransform();
            tint.rgb = c.muted || silenced ? rs.common.Prefs.GREY_CLR : colour;
            f.fill.transform.colorTransform = tint;
         }
         else
         {
            this.Rect(mc,cx - 6,TOP + HEIGHT - along,12,along,c.muted ? rs.common.Prefs.GREY_CLR : colour,90);
         }
         f.cap._x = along - f.cap._width / 2;
      }
      else
      {
         this.Rect(mc,cx - 5,TOP,10,HEIGHT,TRACK_CLR,100);
         var y = TOP + HEIGHT * (1 - level / 100);
         this.Rect(mc,cx - 5,y,10,TOP + HEIGHT - y,colour,c.muted ? 30 : 90);
         this.Rect(mc,cx - 30,y - 8,60,16,16777215,100);
      }
      this.Text(mc,"labelTF",x,LABEL_Y,STEP,c.label,22,c.muted || locked || silenced ? rs.common.Prefs.GREY_CLR : colour,rs.common.Prefs.$HEADLINE_FONT);
      if(c.making != "")
      {
         this.Text(mc,"valueTF",x,TOP + HEIGHT + 14,STEP,c.making == "make" ? "NOT MADE" : "MAKING",20,rs.common.Prefs.GREY_CLR_HILITE);
      }
      else if(locked)
      {
         this.Text(mc,"valueTF",x,TOP + HEIGHT + 14,STEP,"OFF",20,rs.common.Prefs.GREY_CLR_HILITE);
      }
      else
      {
         this.Text(mc,"valueTF",x,TOP + HEIGHT + 14,STEP,Math.round(level) + "%",20,waiting || silenced || c.muted ? rs.common.Prefs.GREY_CLR_HILITE : rs.common.Prefs.WHITE_CLR);
      }
      if(c.making != "")
      {
         this.Pad(mc,"topTF",px,PAD_TOP,c.making == "make",colour,c.making == "make" ? "MAKE" : c.making);
      }
      else if(locked)
      {
         this.Pad(mc,"topTF",px,PAD_TOP,false,colour,"OFF");
      }
      else if(c.kind == "all")
      {
         this.Pad(mc,"topTF",px,PAD_TOP,true,c.muted ? MUTED_CLR : ON_CLR,c.muted ? "MUTED" : "SOUND");
      }
      else
      {
         var off = c.stem ? this.Dim(colour) : (waiting ? this.Dim(MUTED_CLR) : MUTED_CLR);  // (a stem muted: dimmed)
         this.Pad(mc,"topTF",px,PAD_TOP,true,c.muted ? off : colour,c.muted ? "MUTED" : "ON");
      }
      if(c.lights < 0)
      {
         this.Text(mc,"bottomTF",x,PAD_TOP + PAD_GAP,STEP,"",14,rs.common.Prefs.GREY_CLR);
      }
      else
      {
         this.Pad(mc,"bottomTF",px,PAD_TOP + PAD_GAP,c.lights > 0,colour,c.kind == "drums" ? "BEAT" : "LIGHTS");
      }
   }
   // A change for riffloop (a value: the column's last only)
   function Say(text, id)
   {
      if(id != undefined)
      {
         for(var k = this.mChanges.length - 1; k >= 0; k--)
         {
            if(this.mChanges[k].indexOf(id + "=") == 0 && this.mChanges[k].indexOf("mute") < 0 && this.mChanges[k].indexOf("lights") < 0)
            {
               this.mChanges.splice(k,1);
            }
         }
      }
      this.mChanges.push(text);
   }
   function TakeChange()
   {
      if(this.mChanges.length == 0)
      {
         return "";
      }
      return String(this.mChanges.shift());
   }
   function SetValue(i, value)
   {
      var c = this.mCols[i];
      if(c == undefined || this.Locked(c))
      {
         return undefined;
      }
      value = Math.max(0,Math.min(100,Math.round(value)));
      var now = getTimer();
      var d;
      var p;
      if(c.kind == "all")
      {
         d = value - c.value;
         var base = i < COLUMNS ? 0 : COLUMNS;
         for(var k = base; k < base + COLUMNS; k++)
         {
            p = this.mCols[k];
            if(p != undefined && p.kind != "all" && p.kind != "music" && !this.Locked(p) && d != 0)
            {
               p.value = Math.max(0,Math.min(100,p.value + d));
               p.held = now;
               this.Say(p.id + "=" + Math.round(p.value),p.id);
            }
         }
      }
      else if(value != c.value)
      {
         c.value = value;
         c.held = now;
         this.Say(c.id + "=" + value,c.id);
      }
      this.AllValue();
      this.DrawAll();
   }
   function TopPad(i)
   {
      var c = this.mCols[i];
      if(c == undefined || c.state == "off")
      {
         return undefined;
      }
      if(c.making != "")  // (not made: made, once)
      {
         if(c.making == "make")
         {
            this.Say(c.id + "=mute");
            c.making = "0%";
            c.heldMake = getTimer();
            this.DrawColumn(i);
         }
         return undefined;
      }
      c.muted = !c.muted;
      c.heldMute = getTimer();
      this.Say(c.id + "=mute");
      if(c.kind == "all")  // (its page's columns with it)
      {
         this.DrawAll();
      }
      else
      {
         this.DrawColumn(i);
      }
   }
   function BottomPad(i)
   {
      var c = this.mCols[i];
      if(c == undefined || c.lights < 0)
      {
         return undefined;
      }
      c.lights = c.lights > 0 ? 0 : 1;  // (shown at once: riffloop's rows say it next)
      c.heldLights = getTimer();
      this.Say(c.id + "=lights");
      this.DrawColumn(i);
   }
   function Focus(i)
   {
      var base = this.Base();
      if(i < base || i >= base + COLUMNS || this.mCols[i] == undefined || i == this.mFocus)
      {
         return undefined;
      }
      var was = this.mFocus;
      this.mFocus = i;
      if(this.Tones())
      {
         this.DrawToneColumn(was);
         this.DrawToneColumn(i);
         return undefined;
      }
      this.DrawColumn(was);
      this.DrawColumn(i);
   }
   function OnKey(code)
   {
      if(!this.mActive)
      {
         return undefined;
      }
      var c = this.mCols[this.mFocus];
      var base = this.Base();
      if(this.Tones() && (code == 33 || code == 34))
      {
         this.NextField(code == 33 ? 1 : -1);
      }
      else if(this.Tones() && (code == 38 || code == 40))
      {
         this.StepTone(this.mFocus,code == 38 ? 1 : -1);
      }
      else if(this.Tones() && (code == 32 || code == 13))
      {
         this.ToggleFollow(this.mFocus);
      }
      else if(code == 33 || code == 34)
      {
         this.SetPage(code == 33 ? "parts" : "stems",true);
      }
      else if(code == 37)
      {
         var i = this.mFocus - 1;
         while(i >= base && this.mCols[i] == undefined)
         {
            i--;
         }
         this.Focus(i);
      }
      else if(code == 39)
      {
         var j = this.mFocus + 1;
         while(j < base + COLUMNS && this.mCols[j] == undefined)
         {
            j++;
         }
         this.Focus(j);
      }
      else if(code == 38 && c != undefined)
      {
         this.SetValue(this.mFocus,c.value + STEP_KEY);
      }
      else if(code == 40 && c != undefined)
      {
         this.SetValue(this.mFocus,c.value - STEP_KEY);
      }
      else if(code == 13)
      {
         this.TopPad(this.mFocus);
      }
      else if(code == 32)
      {
         this.BottomPad(this.mFocus);
      }
   }
   // The mouse's button (riffloop's): down on a page button, its page; on a fader, dragged; on a pad, pressed
   function Mouse(down)
   {
      if(!this.mActive)
      {
         return undefined;
      }
      if(!down)
      {
         this.mDrag = -1;
         return undefined;
      }
      var mx = this.mPointerX;
      var my = this.mPointerY;
      if(this.Tones())
      {
         this.ToneMouse(mx,my);
         return undefined;
      }
      if(mx >= PAGE_X && mx <= PAGE_X + PAGE_SIZE && my >= PAGE_Y && my <= PAGE_Y + PAGE_GAP + PAGE_SIZE)
      {
         this.SetPage(my < PAGE_Y + PAGE_GAP ? "parts" : "stems",true);
         return undefined;
      }
      var at = Math.floor((mx - LEFT) / STEP);
      var i = this.Base() + at;
      if(at < 0 || at >= COLUMNS || this.mCols[i] == undefined)
      {
         return undefined;
      }
      this.Focus(i);
      var cx = LEFT + at * STEP + STEP / 2;
      if(my >= TOP - 24 && my <= TOP + HEIGHT + 24 && Math.abs(mx - cx) <= 32 && !this.Locked(this.mCols[i]))
      {
         this.mDrag = i;
         this.SetValue(i,100 * (TOP + HEIGHT - my) / HEIGHT);
      }
      else if(Math.abs(mx - cx) <= PAD / 2 && my >= PAD_TOP && my <= PAD_TOP + PAD)
      {
         this.TopPad(i);
      }
      else if(Math.abs(mx - cx) <= PAD / 2 && my >= PAD_TOP + PAD_GAP && my <= PAD_TOP + PAD_GAP + PAD)
      {
         this.BottomPad(i);
      }
   }
   // TONES: the mouse's button down on its ▲ (the next page), a column's ▲ ▼ (its tone a step on, back), its pad below
   function ToneMouse(mx, my)
   {
      if(mx >= PAGE_X && mx <= PAGE_X + PAGE_SIZE && my >= PAGE_Y && my <= PAGE_Y + PAGE_SIZE)
      {
         this.NextField(1);
         return undefined;
      }
      var i = Math.floor((mx - LEFT) / STEP);
      if(i < 0 || i >= COLUMNS - 1 || this.mCols[i] == undefined)
      {
         return undefined;
      }
      this.Focus(i);
      var cx = LEFT + i * STEP + STEP / 2;
      if(Math.abs(mx - cx) <= 26 && my >= STEP_UP_Y - 4 && my <= STEP_UP_Y + 34)
      {
         this.StepTone(i,1);
      }
      else if(Math.abs(mx - cx) <= 26 && my >= STEP_DOWN_Y - 4 && my <= STEP_DOWN_Y + 34)
      {
         this.StepTone(i,-1);
      }
      else if(Math.abs(mx - cx) <= PAD / 2 && my >= PAD_TOP + PAD_GAP && my <= PAD_TOP + PAD_GAP + PAD)
      {
         this.ToggleFollow(i);
      }
   }
   function OnFrame()
   {
   }
}
