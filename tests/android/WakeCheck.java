package cat.micaos.pocket;

public final class WakeCheck {
  private static void must(boolean pass){if(!pass)throw new AssertionError();}
  public static void main(String[] args) {
    WakePlan spring=WakePlan.parse("=2279159024,0,150,1,0,1774661400,0,0,0,0,0,0,0");
    WakePlan fall=WakePlan.parse("=3050948000,0,150,1,0,1792888200,0,0,0,0,0,0,0");
    must(spring.label(spring.after(0,1774661400)).equals("30/03 · 02:30"));
    must(fall.after(0,1792888200)==1792888200+90000);
    String fixture="=2343325674,1,420,1,2,1782975600,1782975900,0,0,0,0,0,0";
    WakePlan daily=WakePlan.parse(fixture);
    must(WakePlan.parse(fixture+",")==null&&WakePlan.parse(fixture.replace("420","421"))==null);
    must(WakePlan.Event.read("9,1782975600")==null&&WakePlan.Event.read("1,0000000000")==null);
    long[] done=new long[8],later=new long[8];
    long morning=1782975600;
    must(daily.next(morning,done,later).key().equals("0,1782975600"));
    done[0]=morning;later[7]=morning+301;
    must(daily.next(morning,done,later).key().equals("1,1782975900"));
    done[1]=morning+300;
    must(daily.next(morning+300,done,later).key().equals("7,1782975901"));
    must(daily.next(morning+400,done,later).time==morning+86400);
    System.out.println("Android · exact occurrences, clock change, revision rejection, overlapping snoozes OK");
  }
}
