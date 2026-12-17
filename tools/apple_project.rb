#!/usr/bin/env ruby
# Optional regeneration with xcodeproj 1.27.0. Open the checked-in project to build.
require 'xcodeproj'
Dir.chdir(File.expand_path('../companion/apple',__dir__))
project=Xcodeproj::Project.new('MicaPocket.xcodeproj')
project.root_object.development_region = 'ca'
project.root_object.known_regions = ['ca','en','Base']
phone=project.new_target(:application,'MicaPocket',:ios,'17.0')
wrist=project.new_target(:application,'MicaWrist',:watchos,'10.0')
files=Dir.glob("*.swift").sort.map {|f|project.main_group.new_file(f)}
phone.add_file_references(files)
r=project.main_group.new_group("Resources","Resources")
r.new_file("iOS.plist")
r.new_file("Mac.plist")
phone.resources_build_phase.add_file_reference(r.new_file("Assets.xcassets"))
studio=phone.new_shell_script_build_phase('Build offline workshop')
studio.input_paths=['../../tools/atelier.py','../../tools/diary.py',*Dir.glob('../../calendar/**/*').select{|p|File.file?(p)}.sort,'../../mascotes/receptes.json',*Dir.glob('../../atelier/*').sort,*Dir.glob('../../apps/*.micaapp').sort,*Dir.glob('../../sdk/*.js').sort,*Dir.glob('../../designs/*/*.mica*').sort].map{|path| '$(SRCROOT)/'+path}
studio.output_paths=['$(TARGET_BUILD_DIR)/$(UNLOCALIZED_RESOURCES_FOLDER_PATH)/Taller.html','$(TARGET_BUILD_DIR)/$(UNLOCALIZED_RESOURCES_FOLDER_PATH)/Calendari.html']
studio.shell_script='set -eu
python3 -B "$SCRIPT_INPUT_FILE_0" "$SCRIPT_OUTPUT_FILE_0"
python3 -B "$SCRIPT_INPUT_FILE_1" "$SCRIPT_OUTPUT_FILE_1"
'
watch=project.main_group.new_group("Watch","Watch")
watch.new_file("Watch.plist")
watch.new_file("Watch.entitlements")
wrist.resources_build_phase.add_file_reference(watch.new_file("Assets.xcassets"))
watch_files=Dir.glob("Watch/*.swift").sort.map {|f|watch.new_file(File.basename(f))}
watch_files+=files.select { |ref| %w[Character.swift Seed.swift WristLink.swift].include?(ref.path) }
wrist.add_file_references(watch_files)
phone.add_dependency(wrist)
embed=phone.new_copy_files_build_phase('Embed Watch Content')
embed.dst_subfolder_spec='16'
embed.dst_path='$(CONTENTS_FOLDER_PATH)/Watch'
embed.add_file_reference(wrist.product_reference).settings={'ATTRIBUTES'=>['RemoveHeadersOnCopy']}
[phone,wrist].each do |target|
  is_watch=target==wrist
  # The project generator otherwise hard-codes an old iOS SDK into the path.
  target.frameworks_build_phase.files_references.each do |ref|
    ref.source_tree='SDKROOT'
    ref.path='System/Library/Frameworks/'+File.basename(ref.path)
  end
  target.build_configurations.each do |c|
    s=c.build_settings
    s['SWIFT_VERSION']='5.0'
    s['PRODUCT_BUNDLE_IDENTIFIER']=is_watch ? '$(MICA_APP_ID).watchkitapp' : '$(MICA_APP_ID)'
    s['TARGETED_DEVICE_FAMILY']=is_watch ? '4' : '1,2'
    s['CODE_SIGN_STYLE']='Automatic'
    s['GENERATE_INFOPLIST_FILE']='NO'
    s['INFOPLIST_FILE']=is_watch ? 'Watch/Watch.plist' : 'Resources/iOS.plist'
    s['PRODUCT_NAME']='$(TARGET_NAME)'
    s['MARKETING_VERSION']='0.9.0'
    s.delete('ASSETCATALOG_COMPILER_GLOBAL_ACCENT_COLOR_NAME')
    s['ASSETCATALOG_COMPILER_APPICON_NAME']='AppIcon'
    s['LD_RUNPATH_SEARCH_PATHS']=['$(inherited)','@executable_path/Frameworks']
    s['SWIFT_OPTIMIZATION_LEVEL']=c.name=='Debug' ? '-Onone' : '-O'
    s['ENABLE_PREVIEWS']='YES'
    if is_watch
      s['SDKROOT']='watchos'
      s['SUPPORTED_PLATFORMS']='watchos watchsimulator'
      s['WATCHOS_DEPLOYMENT_TARGET']='10.0'
      s['SKIP_INSTALL']='YES'
      s['MICA_ENTITLEMENTS_YES']='Watch/Watch.entitlements'
      s['MICA_CONDITIONS_YES']='MICA_HEALTH'
      s['CODE_SIGN_ENTITLEMENTS']='$(MICA_ENTITLEMENTS_$(MICA_HEALTH))'
      s['SWIFT_ACTIVE_COMPILATION_CONDITIONS']='$(inherited) $(MICA_CONDITIONS_$(MICA_HEALTH))'
    else
      s['SDKROOT']='iphoneos'
      s['SUPPORTED_PLATFORMS']='iphoneos iphonesimulator'
      s['SUPPORTS_MACCATALYST']='NO'
      s['IPHONEOS_DEPLOYMENT_TARGET']='17.0'
    end
  end
end
project.build_configurations.each do |c|
  c.build_settings['SWIFT_VERSION']='5.0'
  c.build_settings['MICA_APP_ID']='cat.micaos.pocket'
  c.build_settings['MICA_HEALTH']='YES'
end
project.predictabilize_uuids
project.save
[phone,wrist].each do |target|
  scheme=Xcodeproj::XCScheme.new
  scheme.add_build_target(target)
  scheme.set_launch_target(target)
  scheme.save_as(project.path,target.name,true)
end
check=Xcodeproj::Project.open(project.path)
raise unless check.targets.first.source_build_phase.files.count==files.size
raise unless check.targets.last.source_build_phase.files.count==watch_files.size
raise unless check.targets.first.dependencies.first.target==check.targets.last
raise unless check.targets.first.copy_files_build_phases.first.files_references.first==check.targets.last.product_reference
check.files.each { |f| raise f.path if f.source_tree=='<group>' && !f.real_path.exist? }
puts "Xcode project reopened with #{files.size} iOS and #{watch_files.size} watchOS sources"
