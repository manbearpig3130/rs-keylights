// RS-Keylights' mixer, laid out as the Launchkey's mixer page: eight columns (the song's parts 1 to 5, the game's
// Music, the Launchkey keys, all of them), each with its name, a fader and its percent, and two pads below it: on top
// its mute (the part's colour playing, red muted; all's: the sound on or off), below its lit keys (on or off; the drum
// part's: the beat lights). Its rows come from riffloop (the screen's data: Buttons, a row each,
// by SortOrder); what's done here goes back one change at a time through RskTake (the frame's), which riffloop asks
// each frame: "ID=PERCENT", "ID=mute", "ID=lights".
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
   static var LEFT = 80;
   static var STEP = 140;
   static var TOP = 150;
   static var HEIGHT = 300;
   static var PAD_W = 104;
   static var PAD_H = 40;
   static var PAD_TOP = 515;
   static var PAD_GAP = 52;
   static var STEP_KEY = 5;
   static var HOLD_MS = 600;
   static var MUTED_CLR = 16719904;
   static var ON_CLR = 65320;
   static var OFF_CLR = 3158064;
   static var TRACK_CLR = 5263440;
   static var FOCUS_CLR = 2483199;
   var mCols;
   var mFocus;
   var mDrag;
   var mChanges;
   var mActive;
   var mHelp;
   var mPointerX;
   var mPointerY;
   function MixerScene()
   {
      super();
      this.mCols = new Array();
      this.mChanges = new Array();
      this.mFocus = 0;
      this.mDrag = -1;
      this.mActive = false;
      this.mPointerX = -1;
      this.mPointerY = -1;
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
      this.ReadRows(true);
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
      this.mImages.background = this.attachMovie("tools_frame_9slice","backgroundMC",this.getNextHighestDepth(),{_x:40,_y:30,_width:1200,_height:660,_alpha:85});
   }
   function InitTextFields()
   {
      this.CreateTextField("titleTF",this.getNextHighestDepth(),{_x:LEFT,_y:44,text:"RS-KEYLIGHTS MIXER",format:{font:rs.common.Prefs.$HEADLINE_FONT,size:30,color:rs.common.Prefs.WHITE_CLR}});
      this.mHelp = this.CreateTextField("helpTF",this.getNextHighestDepth(),{_x:LEFT,_y:628,text:"LEFT/RIGHT: COLUMN    UP/DOWN: LEVEL    RETURN: TOP PAD    SPACE: BOTTOM PAD    MOUSE: DRAG, CLICK",format:{font:rs.common.Prefs.$BODY_FONT,size:16,color:rs.common.Prefs.GREY_CLR_HILITE}});
   }
   // The rows into columns, by their SortOrder (first: everything; later: what riffloop says now, but not a column's
   // value or mute changed here a moment ago, which riffloop's rows are still behind)
   function ReadRows(first)
   {
      var rows = this.mDataObj.Buttons;
      var now = getTimer();
      for(var id in rows)
      {
         var r = rows[id];
         var i = Number(r.SortOrder);
         if(isNaN(i) || i < 0 || i >= COLUMNS)
         {
            continue;
         }
         var c = this.mCols[i];
         if(c == undefined || c.id != r.ID)
         {
            c = {id:r.ID,held:0,heldMute:0};
            this.mCols[i] = c;
            first = true;
         }
         c.label = r.Label;
         c.kind = r.Kind;
         c.lights = r.Lights == undefined ? -1 : Number(r.Lights);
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
   // All's fader: the loudest of the parts' (moving it moves them all as much)
   function AllValue()
   {
      var most = 0;
      var c;
      for(var i = 0; i < COLUMNS; i++)
      {
         c = this.mCols[i];
         if(c != undefined && c.kind != "all" && c.kind != "music" && c.value > most)
         {
            most = c.value;
         }
      }
      for(i = 0; i < COLUMNS; i++)
      {
         c = this.mCols[i];
         if(c != undefined && c.kind == "all")
         {
            c.value = most;
         }
      }
   }
   function KindColour(kind)
   {
      if(kind == "lead")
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
   function Text(mc, name, x, y, w, text, size, colour)
   {
      var tf = mc[name];
      if(tf == undefined)
      {
         tf = mc.createTextField(name,mc.getNextHighestDepth(),x,y,w,size + 10);
         tf.embedFonts = true;
         tf.selectable = false;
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
   function DrawAll()
   {
      for(var i = 0; i < COLUMNS; i++)
      {
         this.DrawColumn(i);
      }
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
      var x = LEFT + i * STEP;
      var cx = x + STEP / 2;
      if(c == undefined)
      {
         this.Text(mc,"labelTF",x,100,STEP,"",20,rs.common.Prefs.GREY_CLR);
         this.Text(mc,"valueTF",x,TOP + HEIGHT + 10,STEP,"",20,rs.common.Prefs.GREY_CLR);
         this.Text(mc,"topTF",x,PAD_TOP + 8,STEP,"",16,rs.common.Prefs.GREY_CLR);
         this.Text(mc,"bottomTF",x,PAD_TOP + PAD_GAP + 8,STEP,"",16,rs.common.Prefs.GREY_CLR);
         return undefined;
      }
      var colour = this.KindColour(c.kind);
      if(i == this.mFocus)
      {
         mc.lineStyle(3,FOCUS_CLR,100);
         mc.moveTo(x + 6,90);
         mc.lineTo(x + STEP - 6,90);
         mc.lineTo(x + STEP - 6,PAD_TOP + PAD_GAP + PAD_H + 10);
         mc.lineTo(x + 6,PAD_TOP + PAD_GAP + PAD_H + 10);
         mc.lineTo(x + 6,90);
         mc.lineStyle(undefined);
      }
      this.Rect(mc,cx - 5,TOP,10,HEIGHT,TRACK_CLR,100);
      var level = Math.max(0,Math.min(100,c.value));
      var y = TOP + HEIGHT * (1 - level / 100);
      this.Rect(mc,cx - 5,y,10,TOP + HEIGHT - y,colour,c.muted ? 30 : 90);
      this.Rect(mc,cx - 30,y - 8,60,16,c.muted ? rs.common.Prefs.GREY_CLR : 16777215,100);
      this.Text(mc,"labelTF",x,100,STEP,c.label,20,c.muted ? rs.common.Prefs.GREY_CLR : colour);
      this.Text(mc,"valueTF",x,TOP + HEIGHT + 10,STEP,Math.round(level) + "%",20,rs.common.Prefs.WHITE_CLR);
      var px = cx - PAD_W / 2;
      if(c.kind == "music")
      {
         this.Text(mc,"topTF",x,PAD_TOP + 8,STEP,"",16,rs.common.Prefs.GREY_CLR);
      }
      else if(c.kind == "all")
      {
         this.Rect(mc,px,PAD_TOP,PAD_W,PAD_H,c.muted ? MUTED_CLR : ON_CLR,100);
         this.Text(mc,"topTF",x,PAD_TOP + 8,STEP,c.muted ? "SOUND OFF" : "SOUND ON",16,rs.common.Prefs.WHITE_CLR);
      }
      else
      {
         this.Rect(mc,px,PAD_TOP,PAD_W,PAD_H,c.muted ? MUTED_CLR : colour,100);
         this.Text(mc,"topTF",x,PAD_TOP + 8,STEP,c.muted ? "MUTED" : "ON",16,c.muted || c.kind == "drums" ? 0 : 16777215);
      }
      if(c.lights < 0)
      {
         this.Text(mc,"bottomTF",x,PAD_TOP + PAD_GAP + 8,STEP,"",16,rs.common.Prefs.GREY_CLR);
      }
      else
      {
         var lit = c.lights > 0;
         this.Rect(mc,px,PAD_TOP + PAD_GAP,PAD_W,PAD_H,lit ? colour : OFF_CLR,100);
         var said = c.kind == "drums" ? (lit ? "BEAT ON" : "BEAT OFF") : (lit ? "LIGHTS ON" : "LIGHTS OFF");
         this.Text(mc,"bottomTF",x,PAD_TOP + PAD_GAP + 8,STEP,said,16,lit && c.kind == "drums" ? 0 : 16777215);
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
      if(c == undefined)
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
         for(var k = 0; k < COLUMNS; k++)
         {
            p = this.mCols[k];
            if(p != undefined && p.kind != "all" && p.kind != "music" && d != 0)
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
      if(c == undefined || c.kind == "music")
      {
         return undefined;
      }
      c.muted = !c.muted;
      c.heldMute = getTimer();
      this.Say(c.id + "=mute");
      this.DrawColumn(i);
   }
   function BottomPad(i)
   {
      var c = this.mCols[i];
      if(c == undefined || c.lights < 0)
      {
         return undefined;
      }
      this.Say(c.id + "=lights");
   }
   function Focus(i)
   {
      if(i < 0 || i >= COLUMNS || this.mCols[i] == undefined || i == this.mFocus)
      {
         return undefined;
      }
      var was = this.mFocus;
      this.mFocus = i;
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
      if(code == 37)
      {
         var i = this.mFocus - 1;
         while(i >= 0 && this.mCols[i] == undefined)
         {
            i--;
         }
         this.Focus(i);
      }
      else if(code == 39)
      {
         var j = this.mFocus + 1;
         while(j < COLUMNS && this.mCols[j] == undefined)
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
   // The mouse's button (riffloop's): down on a fader, dragged; on a pad, pressed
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
      var i = Math.floor((mx - LEFT) / STEP);
      if(i < 0 || i >= COLUMNS || this.mCols[i] == undefined)
      {
         return undefined;
      }
      this.Focus(i);
      var cx = LEFT + i * STEP + STEP / 2;
      if(my >= TOP - 20 && my <= TOP + HEIGHT + 20 && Math.abs(mx - cx) <= 40)
      {
         this.mDrag = i;
         this.SetValue(i,100 * (TOP + HEIGHT - my) / HEIGHT);
      }
      else if(Math.abs(mx - cx) <= PAD_W / 2 && my >= PAD_TOP && my <= PAD_TOP + PAD_H)
      {
         this.TopPad(i);
      }
      else if(Math.abs(mx - cx) <= PAD_W / 2 && my >= PAD_TOP + PAD_GAP && my <= PAD_TOP + PAD_GAP + PAD_H)
      {
         this.BottomPad(i);
      }
   }
   function OnFrame()
   {
   }
}
